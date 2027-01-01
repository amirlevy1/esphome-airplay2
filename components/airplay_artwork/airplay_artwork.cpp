#include "airplay_artwork.h"

#include <algorithm>
#include <cinttypes>
#include <cstring>

#include "esp_heap_caps.h"
#include "esphome/components/airplay_receiver/transport/rtsp_events.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::airplay_artwork {

static const char *const TAG = "airplay_artwork";

// Longest one loop pass may spend decoding, so the rest of the device keeps up.
static constexpr uint32_t PASS_BUDGET_MS = 15;

int32_t MemorySource::read(uint8_t *buf, uint32_t len) {
  const size_t n = std::min<size_t>(len, this->size_ - this->pos_);
  memcpy(buf, this->data_ + this->pos_, n);
  this->pos_ += n;
  return n;
}

bool MemorySource::seek(uint32_t position) {
  if (position > this->size_)
    return false;
  this->pos_ = position;
  return true;
}

AirPlayArtwork::AirPlayArtwork(int width, int height, image::ImageType type, image::Transparency transparency,
                               uint16_t brightness)
    : RuntimeImage(runtime_image::JPEG, type, transparency, nullptr, false, width, height), brightness_(brightness) {
  this->set_double_buffer(true);  // the old picture stays up until the new one is complete
}

void AirPlayArtwork::setup() { airplay_receiver::transport_artwork_register(&AirPlayArtwork::on_artwork, this); }

void AirPlayArtwork::dump_config() {
  ESP_LOGCONFIG(TAG, "AirPlay artwork: brightness %u/256", (unsigned) this->brightness_);
}

void AirPlayArtwork::free_picture(Picture *picture) {
  if (picture == nullptr)
    return;
  heap_caps_free(picture->data);
  delete picture;
}

// Network task: copy the picture and leave the work to the main loop.
void AirPlayArtwork::on_artwork(const uint8_t *data, size_t len, void *user) {
  auto *picture = new Picture{nullptr, 0};
  if (data != nullptr && len > 0) {
    picture->data = static_cast<uint8_t *>(heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (picture->data == nullptr) {
      ESP_LOGW(TAG, "No memory for a %zu byte picture", len);
    } else {
      memcpy(picture->data, data, len);
      picture->size = len;
    }
  }
  free_picture(static_cast<AirPlayArtwork *>(user)->pending_.exchange(picture));
}

void AirPlayArtwork::clear() {
  free_picture(this->pending_.exchange(nullptr));
  if (this->is_decoding())
    this->abort_decode();
  free_picture(this->current_);
  this->current_ = nullptr;
  this->ready_ = false;
}

void AirPlayArtwork::start_(Picture *picture) {
  if (this->is_decoding())
    this->abort_decode();
  free_picture(this->current_);
  this->current_ = picture;
  this->received_ms_ = millis();
  this->started_ = millis();

  if (picture->size < 8) {
    this->finish_(false);
    return;
  }
  if (picture->data[0] != 0xFF || picture->data[1] != 0xD8) {
    ESP_LOGW(TAG, "Only JPEG pictures are supported (this one starts with %02X %02X)", picture->data[0],
             picture->data[1]);
    this->finish_(false);
    return;
  }
  if (!this->begin_decode(picture->size)) {
    this->finish_(false);
    return;
  }
  this->source_.set(picture->data, picture->size);
  const int err = this->begin_source(&this->source_);
  if (err != 0) {
    ESP_LOGW(TAG, "Could not open the picture: %s", runtime_image::decode_error_to_string(err));
    this->finish_(false);
  }
}

void AirPlayArtwork::loop() {
  Picture *next = this->pending_.exchange(nullptr);
  if (next != nullptr) {
    this->start_(next);
    return;
  }
  if (this->current_ == nullptr)
    return;

  const uint32_t begin = millis();
  do {
    const int result = this->decode_step();
    if (result != runtime_image::DECODE_STEP_MORE) {
      this->finish_(result == runtime_image::DECODE_STEP_DONE);
      return;
    }
  } while (millis() - begin < PASS_BUDGET_MS);
}

void AirPlayArtwork::finish_(bool ok) {
  const size_t size = this->current_->size;
  if (this->is_decoding()) {
    if (ok) {
      this->darken_();
      ok = this->end_decode();
    } else {
      this->abort_decode();
    }
  }
  free_picture(this->current_);
  this->current_ = nullptr;
  this->ready_ = ok;
  if (size > 0) {
    ESP_LOGI(TAG, "Picture of %zu bytes %s in %" PRIu32 " ms", size, ok ? "ready" : "failed",
             millis() - this->started_);
  }
}

void AirPlayArtwork::darken_() {
  if (this->buffer_ == nullptr || this->brightness_ >= 256)
    return;
  auto *pixel = reinterpret_cast<uint16_t *>(this->buffer_);  // little-endian RGB565
  const uint32_t scale = this->brightness_;
  for (int i = this->buffer_width_ * this->buffer_height_; i > 0; i--, pixel++) {
    const uint32_t p = *pixel;
    *pixel = ((((p >> 11) * scale) >> 8) << 11) | (((((p >> 5) & 0x3F) * scale) >> 8) << 5) | (((p & 0x1F) * scale) >> 8);
  }
}

}  // namespace esphome::airplay_artwork

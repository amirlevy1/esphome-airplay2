#pragma once

#include <atomic>

#include "esphome/components/runtime_image/runtime_image.h"
#include "esphome/core/component.h"

namespace esphome::airplay_artwork {

/// Reads a picture that is already complete in memory.
class MemorySource : public runtime_image::DecodeSource {
 public:
  void set(const uint8_t *data, size_t size) {
    this->data_ = data;
    this->size_ = size;
    this->pos_ = 0;
  }
  int32_t read(uint8_t *buf, uint32_t len) override;
  bool seek(uint32_t position) override;

 protected:
  const uint8_t *data_{nullptr};
  size_t size_{0};
  size_t pos_{0};
};

class AirPlayArtwork : public Component, public runtime_image::RuntimeImage {
 public:
  AirPlayArtwork(int width, int height, image::ImageType type, image::Transparency transparency, uint16_t brightness);

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  /// True when a picture is ready to show. Main loop only.
  bool has_artwork() const { return this->ready_; }
  /// When the last picture arrived, in millis().
  uint32_t received_ms() const { return this->received_ms_; }
  /// Forget the picture, for example when playback ends. Main loop only.
  void clear();

 protected:
  struct Picture {
    uint8_t *data;
    size_t size;  // 0 = the sender has no artwork for this song
  };

  static void on_artwork(const uint8_t *data, size_t len, void *user);
  static void free_picture(Picture *picture);
  void start_(Picture *picture);
  void finish_(bool ok);
  void darken_();

  std::atomic<Picture *> pending_{nullptr};  // handed over by the network task
  Picture *current_{nullptr};                // being decoded
  bool ready_{false};
  uint16_t brightness_;
  uint32_t started_{0};
  uint32_t received_ms_{0};
  MemorySource source_;
};

}  // namespace esphome::airplay_artwork

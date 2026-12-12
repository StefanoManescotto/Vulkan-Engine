#pragma once

enum class ImageRole {
    SRGB,
    LINEAR,
};

struct Image {
    int width;
    int height;
    int channels = 4;
    ImageRole role = ImageRole::LINEAR;
    unsigned char* data;
};

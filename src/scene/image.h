#pragma once

enum class ImageRole {
    SRGB,
    LINEAR,
};

struct Image {
    int width;
    int height;
    int channels;
    ImageRole role;
    unsigned char* data;
};

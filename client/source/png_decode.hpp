#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Decodes any libpng-supported PNG into RGBA8 pixels (top row first).
bool decodePng(const uint8_t* data, size_t size, std::vector<uint8_t>* rgba, uint32_t* width, uint32_t* height, std::string* err);

// Reads a PNG file from the filesystem (for example romfs:/fonts/ui_font.png).
bool loadPngFile(const char* path, std::vector<uint8_t>* rgba, uint32_t* width, uint32_t* height, std::string* err);

// Bilinear RGBA8 resize. Used to make compact 256x256 hub icons.
void resizeRgba(const std::vector<uint8_t>& src, uint32_t sw, uint32_t sh, std::vector<uint8_t>* dst, uint32_t dw, uint32_t dh);

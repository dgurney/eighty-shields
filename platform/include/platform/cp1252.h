// Windows-1252, the game's ANSI code page: conversion to and from Unicode
// and UTF-8 (the host's encoding), and its case mapping.
// Our own table: iconv (which SDL_iconv uses where available) rejects the
// five bytes Windows maps to U+0081 and the like, and doesn't map case.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace platform::cp1252 {

char32_t to_unicode(uint8_t b);
// Empty if the character has no code page 1252 byte.
std::optional<uint8_t> from_unicode(char32_t u);

std::string to_utf8(std::string_view s);
// Characters without a code page 1252 byte, and invalid UTF-8, become '?'
// (WideCharToMultiByte's default character).
std::string from_utf8(std::string_view s);

// Case mapping as CharUpperA, CharLowerA and LCMapStringA do it.
uint8_t to_upper(uint8_t b);
uint8_t to_lower(uint8_t b);
std::string to_lower(std::string_view s);

void widen(const uint8_t* src, char16_t* dst, int32_t count);
void narrow(const char16_t* src, uint8_t* dst, int32_t count);
void byte_types(const uint8_t* src, uint16_t* dst, int32_t count, bool classify);
void map_bytes(const uint8_t* src, uint8_t* dst, int32_t count, bool upper, bool lower);
void wide_types(const char16_t* src, uint16_t* dst, int32_t count, bool classify);
void map_wide(const char16_t* src, char16_t* dst, int32_t count, bool upper, bool lower);
int compare_bytes(const uint8_t* first, int32_t n1, const uint8_t* second, int32_t n2, bool fold);
int compare_wide(const char16_t* first, int32_t n1, const char16_t* second, int32_t n2, bool fold);
void copy_bounded(char* dst, const char* src, uint32_t capacity);
void uppercase(char* text);

} // namespace platform::cp1252

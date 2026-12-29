// WebP pictures: reading them. For image.h. It is all here, because Windows has no part for it on every computer.
// There are two kinds: with a loss (VP8, like a jpg), and exact (VP8L, like a png). The first kind can have its transparency beside it.
// The file can come from a visitor: every size and place in it is checked. It runs on another thread and never stops the program.
#ifndef AN_WEBP_H
#define AN_WEBP_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-braces"

typedef enum { AN_WP_GOOD, AN_WP_OTHER, AN_WP_BROKEN, AN_WP_MEMORY } an_wp_result;
#define AN_WP_TREES ((int64_t)200 << 20) // bytes for the trees of one picture

// ---------- The fixed tables of the format ----------

static const uint8_t an_wp_coeffs[4][8][3][11] = {
  128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  128, 253, 136, 254, 255, 228, 219, 128, 128, 128, 128, 128, 189, 129, 242, 255, 227, 213, 255, 219, 128, 128, 128, 106, 126, 227, 252, 214, 209, 255, 255, 128,
  128, 128, 1, 98, 248, 255, 236, 226, 255, 255, 128, 128, 128, 181, 133, 238, 254, 221, 234, 255, 154, 128, 128, 128, 78, 134, 202, 247, 198, 180, 255, 219, 128,
  128, 128, 1, 185, 249, 255, 243, 255, 128, 128, 128, 128, 128, 184, 150, 247, 255, 236, 224, 128, 128, 128, 128, 128, 77, 110, 216, 255, 236, 230, 128, 128, 128,
  128, 128, 1, 101, 251, 255, 241, 255, 128, 128, 128, 128, 128, 170, 139, 241, 252, 236, 209, 255, 255, 128, 128, 128, 37, 116, 196, 243, 228, 255, 255, 255, 128,
  128, 128, 1, 204, 254, 255, 245, 255, 128, 128, 128, 128, 128, 207, 160, 250, 255, 238, 128, 128, 128, 128, 128, 128, 102, 103, 231, 255, 211, 171, 128, 128, 128,
  128, 128, 1, 152, 252, 255, 240, 255, 128, 128, 128, 128, 128, 177, 135, 243, 255, 234, 225, 128, 128, 128, 128, 128, 80, 129, 211, 255, 194, 224, 128, 128, 128,
  128, 128, 1, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 246, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 255, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  128, 198, 35, 237, 223, 193, 187, 162, 160, 145, 155, 62, 131, 45, 198, 221, 172, 176, 220, 157, 252, 221, 1, 68, 47, 146, 208, 149, 167, 221, 162, 255, 223, 128,
  1, 149, 241, 255, 221, 224, 255, 255, 128, 128, 128, 184, 141, 234, 253, 222, 220, 255, 199, 128, 128, 128, 81, 99, 181, 242, 176, 190, 249, 202, 255, 255, 128, 1,
  129, 232, 253, 214, 197, 242, 196, 255, 255, 128, 99, 121, 210, 250, 201, 198, 255, 202, 128, 128, 128, 23, 91, 163, 242, 170, 187, 247, 210, 255, 255, 128, 1,
  200, 246, 255, 234, 255, 128, 128, 128, 128, 128, 109, 178, 241, 255, 231, 245, 255, 255, 128, 128, 128, 44, 130, 201, 253, 205, 192, 255, 255, 128, 128, 128, 1,
  132, 239, 251, 219, 209, 255, 165, 128, 128, 128, 94, 136, 225, 251, 218, 190, 255, 255, 128, 128, 128, 22, 100, 174, 245, 186, 161, 255, 199, 128, 128, 128, 1,
  182, 249, 255, 232, 235, 128, 128, 128, 128, 128, 124, 143, 241, 255, 227, 234, 128, 128, 128, 128, 128, 35, 77, 181, 251, 193, 211, 255, 205, 128, 128, 128, 1,
  157, 247, 255, 236, 231, 255, 255, 128, 128, 128, 121, 141, 235, 255, 225, 227, 255, 255, 128, 128, 128, 45, 99, 188, 251, 195, 217, 255, 224, 128, 128, 128, 1, 1,
  251, 255, 213, 255, 128, 128, 128, 128, 128, 203, 1, 248, 255, 255, 128, 128, 128, 128, 128, 128, 137, 1, 177, 255, 224, 255, 128, 128, 128, 128, 128, 253, 9, 248,
  251, 207, 208, 255, 192, 128, 128, 128, 175, 13, 224, 243, 193, 185, 249, 198, 255, 255, 128, 73, 17, 171, 221, 161, 179, 236, 167, 255, 234, 128, 1, 95, 247, 253,
  212, 183, 255, 255, 128, 128, 128, 239, 90, 244, 250, 211, 209, 255, 255, 128, 128, 128, 155, 77, 195, 248, 188, 195, 255, 255, 128, 128, 128, 1, 24, 239, 251,
  218, 219, 255, 205, 128, 128, 128, 201, 51, 219, 255, 196, 186, 128, 128, 128, 128, 128, 69, 46, 190, 239, 201, 218, 255, 228, 128, 128, 128, 1, 191, 251, 255,
  255, 128, 128, 128, 128, 128, 128, 223, 165, 249, 255, 213, 255, 128, 128, 128, 128, 128, 141, 124, 248, 255, 255, 128, 128, 128, 128, 128, 128, 1, 16, 248, 255,
  255, 128, 128, 128, 128, 128, 128, 190, 36, 230, 255, 236, 255, 128, 128, 128, 128, 128, 149, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 1, 226, 255, 128,
  128, 128, 128, 128, 128, 128, 128, 247, 192, 255, 128, 128, 128, 128, 128, 128, 128, 128, 240, 128, 255, 128, 128, 128, 128, 128, 128, 128, 128, 1, 134, 252, 255,
  255, 128, 128, 128, 128, 128, 128, 213, 62, 250, 255, 255, 128, 128, 128, 128, 128, 128, 55, 93, 255, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 202, 24, 213, 235,
  186, 191, 220, 160, 240, 175, 255, 126, 38, 182, 232, 169, 184, 228, 174, 255, 187, 128, 61, 46, 138, 219, 151, 178, 240, 170, 255, 216, 128, 1, 112, 230, 250,
  199, 191, 247, 159, 255, 255, 128, 166, 109, 228, 252, 211, 215, 255, 174, 128, 128, 128, 39, 77, 162, 232, 172, 180, 245, 178, 255, 255, 128, 1, 52, 220, 246,
  198, 199, 249, 220, 255, 255, 128, 124, 74, 191, 243, 183, 193, 250, 221, 255, 255, 128, 24, 71, 130, 219, 154, 170, 243, 182, 255, 255, 128, 1, 182, 225, 249,
  219, 240, 255, 224, 128, 128, 128, 149, 150, 226, 252, 216, 205, 255, 171, 128, 128, 128, 28, 108, 170, 242, 183, 194, 254, 223, 255, 255, 128, 1, 81, 230, 252,
  204, 203, 255, 192, 128, 128, 128, 123, 102, 209, 247, 188, 196, 255, 233, 128, 128, 128, 20, 95, 153, 243, 164, 173, 255, 203, 128, 128, 128, 1, 222, 248, 255,
  216, 213, 128, 128, 128, 128, 128, 168, 175, 246, 252, 235, 205, 255, 255, 128, 128, 128, 47, 116, 215, 255, 211, 212, 255, 255, 128, 128, 128, 1, 121, 236, 253,
  212, 214, 255, 255, 128, 128, 128, 141, 84, 213, 252, 201, 202, 255, 219, 128, 128, 128, 42, 80, 160, 240, 162, 185, 255, 205, 128, 128, 128, 1, 1, 255, 128, 128,
  128, 128, 128, 128, 128, 128, 244, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 238, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128};
static const uint8_t an_wp_updates[4][8][3][11] = {
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 176, 246, 255, 255, 255, 255, 255, 255, 255, 255, 255, 223, 241, 252, 255, 255, 255, 255, 255, 255, 255, 255, 249, 253, 253, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 244, 252, 255, 255, 255, 255, 255, 255, 255, 255, 234, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 246, 254, 255, 255, 255, 255, 255, 255, 255, 255, 239, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 254, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 254, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 254, 253, 255, 254, 255, 255, 255, 255, 255, 255, 250, 255, 254, 255, 254, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 217, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 225, 252, 241, 253, 255, 255, 254, 255, 255, 255, 255, 234, 250,
  241, 250, 253, 255, 253, 254, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 223, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 238,
  253, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255, 249, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 247, 254, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 252, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255, 250, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 186, 251, 250, 255, 255, 255, 255, 255, 255, 255, 255, 234, 251, 244, 254, 255,
  255, 255, 255, 255, 255, 255, 251, 251, 243, 253, 254, 255, 254, 255, 255, 255, 255, 255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 236, 253, 254, 255,
  255, 255, 255, 255, 255, 255, 255, 251, 253, 253, 254, 254, 255, 255, 255, 255, 255, 255, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 254, 254,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 254,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 248, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 250, 254, 252, 254, 255, 255, 255, 255, 255, 255, 255, 248, 254, 249, 253, 255, 255, 255, 255, 255, 255, 255, 255, 253, 253, 255, 255, 255, 255,
  255, 255, 255, 255, 246, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255, 252, 254, 251, 254, 254, 255, 255, 255, 255, 255, 255, 255, 254, 252, 255, 255, 255,
  255, 255, 255, 255, 255, 248, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 254, 255, 255,
  255, 255, 255, 255, 255, 255, 245, 251, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 251, 253, 255,
  255, 255, 255, 255, 255, 255, 255, 252, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 252, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 249, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  253, 255, 255, 255, 255, 255, 255, 255, 255, 250, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
static const uint8_t an_wp_parts[10][10][9] = {
  231, 120, 48, 89, 115, 113, 120, 152, 112, 152, 179, 64, 126, 170, 118, 46, 70, 95, 175, 69, 143, 80, 85, 82, 72, 155, 103, 56, 58, 10, 171, 218, 189, 17, 13, 152,
  114, 26, 17, 163, 44, 195, 21, 10, 173, 121, 24, 80, 195, 26, 62, 44, 64, 85, 144, 71, 10, 38, 171, 213, 144, 34, 26, 170, 46, 55, 19, 136, 160, 33, 206, 71, 63,
  20, 8, 114, 114, 208, 12, 9, 226, 81, 40, 11, 96, 182, 84, 29, 16, 36, 134, 183, 89, 137, 98, 101, 106, 165, 148, 72, 187, 100, 130, 157, 111, 32, 75, 80, 66, 102,
  167, 99, 74, 62, 40, 234, 128, 41, 53, 9, 178, 241, 141, 26, 8, 107, 74, 43, 26, 146, 73, 166, 49, 23, 157, 65, 38, 105, 160, 51, 52, 31, 115, 128, 104, 79, 12,
  27, 217, 255, 87, 17, 7, 87, 68, 71, 44, 114, 51, 15, 186, 23, 47, 41, 14, 110, 182, 183, 21, 17, 194, 66, 45, 25, 102, 197, 189, 23, 18, 22, 88, 88, 147, 150, 42,
  46, 45, 196, 205, 43, 97, 183, 117, 85, 38, 35, 179, 61, 39, 53, 200, 87, 26, 21, 43, 232, 171, 56, 34, 51, 104, 114, 102, 29, 93, 77, 39, 28, 85, 171, 58, 165,
  90, 98, 64, 34, 22, 116, 206, 23, 34, 43, 166, 73, 107, 54, 32, 26, 51, 1, 81, 43, 31, 68, 25, 106, 22, 64, 171, 36, 225, 114, 34, 19, 21, 102, 132, 188, 16, 76,
  124, 62, 18, 78, 95, 85, 57, 50, 48, 51, 193, 101, 35, 159, 215, 111, 89, 46, 111, 60, 148, 31, 172, 219, 228, 21, 18, 111, 112, 113, 77, 85, 179, 255, 38, 120,
  114, 40, 42, 1, 196, 245, 209, 10, 25, 109, 88, 43, 29, 140, 166, 213, 37, 43, 154, 61, 63, 30, 155, 67, 45, 68, 1, 209, 100, 80, 8, 43, 154, 1, 51, 26, 71, 142,
  78, 78, 16, 255, 128, 34, 197, 171, 41, 40, 5, 102, 211, 183, 4, 1, 221, 51, 50, 17, 168, 209, 192, 23, 25, 82, 138, 31, 36, 171, 27, 166, 38, 44, 229, 67, 87, 58,
  169, 82, 115, 26, 59, 179, 63, 59, 90, 180, 59, 166, 93, 73, 154, 40, 40, 21, 116, 143, 209, 34, 39, 175, 47, 15, 16, 183, 34, 223, 49, 45, 183, 46, 17, 33, 183,
  6, 98, 15, 32, 183, 57, 46, 22, 24, 128, 1, 54, 17, 37, 65, 32, 73, 115, 28, 128, 23, 128, 205, 40, 3, 9, 115, 51, 192, 18, 6, 223, 87, 37, 9, 115, 59, 77, 64, 21,
  47, 104, 55, 44, 218, 9, 54, 53, 130, 226, 64, 90, 70, 205, 40, 41, 23, 26, 57, 54, 57, 112, 184, 5, 41, 38, 166, 213, 30, 34, 26, 133, 152, 116, 10, 32, 134, 39,
  19, 53, 221, 26, 114, 32, 73, 255, 31, 9, 65, 234, 2, 15, 1, 118, 73, 75, 32, 12, 51, 192, 255, 160, 43, 51, 88, 31, 35, 67, 102, 85, 55, 186, 85, 56, 21, 23, 111,
  59, 205, 45, 37, 192, 55, 38, 70, 124, 73, 102, 1, 34, 98, 125, 98, 42, 88, 104, 85, 117, 175, 82, 95, 84, 53, 89, 128, 100, 113, 101, 45, 75, 79, 123, 47, 51,
  128, 81, 171, 1, 57, 17, 5, 71, 102, 57, 53, 41, 49, 38, 33, 13, 121, 57, 73, 26, 1, 85, 41, 10, 67, 138, 77, 110, 90, 47, 114, 115, 21, 2, 10, 102, 255, 166, 23,
  6, 101, 29, 16, 10, 85, 128, 101, 196, 26, 57, 18, 10, 102, 102, 213, 34, 20, 43, 117, 20, 15, 36, 163, 128, 68, 1, 26, 102, 61, 71, 37, 34, 53, 31, 243, 192, 69,
  60, 71, 38, 73, 119, 28, 222, 37, 68, 45, 128, 34, 1, 47, 11, 245, 171, 62, 17, 19, 70, 146, 85, 55, 62, 70, 37, 43, 37, 154, 100, 163, 85, 160, 1, 63, 9, 92, 136,
  28, 64, 32, 201, 85, 75, 15, 9, 9, 64, 255, 184, 119, 16, 86, 6, 28, 5, 64, 255, 25, 248, 1, 56, 8, 17, 132, 137, 255, 55, 116, 128, 58, 15, 20, 82, 135, 57, 26,
  121, 40, 164, 50, 31, 137, 154, 133, 25, 35, 218, 51, 103, 44, 131, 131, 123, 31, 6, 158, 86, 40, 64, 135, 148, 224, 45, 183, 128, 22, 26, 17, 131, 240, 154, 14,
  1, 209, 45, 16, 21, 91, 64, 222, 7, 1, 197, 56, 21, 39, 155, 60, 138, 23, 102, 213, 83, 12, 13, 54, 192, 255, 68, 47, 28, 85, 26, 85, 85, 128, 128, 32, 146, 171,
  18, 11, 7, 63, 144, 171, 4, 4, 246, 35, 27, 10, 146, 174, 171, 12, 26, 128, 190, 80, 35, 99, 180, 80, 126, 54, 45, 85, 126, 47, 87, 176, 51, 41, 20, 32, 101, 75,
  128, 139, 118, 146, 116, 128, 85, 56, 41, 15, 176, 236, 85, 37, 9, 62, 71, 30, 17, 119, 118, 255, 17, 18, 138, 101, 38, 60, 138, 55, 70, 43, 26, 142, 146, 36, 19,
  30, 171, 255, 97, 27, 20, 138, 45, 61, 62, 219, 1, 81, 188, 64, 32, 41, 20, 117, 151, 142, 20, 21, 163, 112, 19, 12, 61, 195, 128, 48, 4, 24};
static const uint8_t an_wp_dc[128] = {
  4, 5, 6, 7, 8, 9, 10, 10, 11, 12, 13, 14, 15, 16, 17, 17, 18, 19, 20, 20, 21, 21, 22, 22, 23, 23, 24, 25, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 37,
  38, 39, 40, 41, 42, 43, 44, 45, 46, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 76,
  77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 91, 93, 95, 96, 98, 100, 101, 102, 104, 106, 108, 110, 112, 114, 116, 118, 122, 124, 126, 128, 130, 132, 134,
  136, 138, 140, 143, 145, 148, 151, 154, 157};
static const uint16_t an_wp_ac[128] = {
  4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45,
  46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 60, 62, 64, 66, 68, 70, 72, 74, 76, 78, 80, 82, 84, 86, 88, 90, 92, 94, 96, 98, 100, 102, 104, 106, 108, 110,
  112, 114, 116, 119, 122, 125, 128, 131, 134, 137, 140, 143, 146, 149, 152, 155, 158, 161, 164, 167, 170, 173, 177, 181, 185, 189, 193, 197, 201, 205, 209, 213,
  217, 221, 225, 229, 234, 239, 245, 249, 254, 259, 264, 269, 274, 279, 284};
static const uint8_t an_wp_near[120] = {
  24, 7, 23, 25, 40, 6, 39, 41, 22, 26, 38, 42, 56, 5, 55, 57, 21, 27, 54, 58, 37, 43, 72, 4, 71, 73, 20, 28, 53, 59, 70, 74, 36, 44, 88, 69, 75, 52, 60, 3, 87, 89,
  19, 29, 86, 90, 35, 45, 68, 76, 85, 91, 51, 61, 104, 2, 103, 105, 18, 30, 102, 106, 34, 46, 84, 92, 67, 77, 101, 107, 50, 62, 120, 1, 119, 121, 83, 93, 17, 31,
  100, 108, 66, 78, 118, 122, 33, 47, 117, 123, 49, 63, 99, 109, 82, 94, 0, 116, 124, 65, 79, 16, 32, 98, 110, 48, 115, 125, 81, 95, 64, 114, 126, 97, 111, 80, 113,
  127, 96, 112};
static const uint8_t an_wp_zigzag[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15};
static const uint8_t an_wp_bands[17] = {0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7, 0};
static const uint8_t an_wp_cat3[] = {173, 148, 140, 0}, an_wp_cat4[] = {176, 155, 140, 135, 0}, an_wp_cat5[] = {180, 157, 141, 134, 130, 0},
  an_wp_cat6[] = {254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0};
static const uint8_t *const an_wp_cats[] = {an_wp_cat3, an_wp_cat4, an_wp_cat5, an_wp_cat6};
enum { AN_WP_DC, AN_WP_TM, AN_WP_VE, AN_WP_HE, AN_WP_RD, AN_WP_VR, AN_WP_LD, AN_WP_VL, AN_WP_HD, AN_WP_HU }; // how a block is guessed from its neighbours
static const int8_t an_wp_tree[18] = {-AN_WP_DC, 1, -AN_WP_TM, 2, -AN_WP_VE, 3, 4, 6, -AN_WP_HE, 5, -AN_WP_RD, -AN_WP_VR, -AN_WP_LD, 7, -AN_WP_VL, 8, -AN_WP_HD, -AN_WP_HU};

static inline int an_wp_clip(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
static inline uint8_t an_wp_byte(int v) { return (uint8_t)an_wp_clip(v, 255); }

// ---------- The guesses and the waves, for reading and writing ----------

#define AN_WP_ROW 32 // from one line to the next in the small picture where a square of 16 dots is made
#define AVG2(a, b) (uint8_t)(((a) + (b) + 1) >> 1)
#define AVG3(a, b, c) (uint8_t)(((a) + 2 * (b) + (c) + 2) >> 2)

static void an_wp_small(uint8_t *d, int how) { // 4 x 4. The dots above (also right of it) and at the left are there
  const uint8_t *top = d - AN_WP_ROW;
  const int A = top[0], B = top[1], C = top[2], D = top[3], E = top[4], F = top[5], G = top[6], H = top[7], X = top[-1];
  const int I = d[-1], J = d[AN_WP_ROW - 1], K = d[2 * AN_WP_ROW - 1], L = d[3 * AN_WP_ROW - 1];
#define AT(x, y) d[(x) + (y) * AN_WP_ROW]
  switch (how) {
    case AN_WP_DC: { int v = (A + B + C + D + I + J + K + L + 4) >> 3; for (int y = 0; y < 4; y++) memset(d + y * AN_WP_ROW, v, 4); break; }
    case AN_WP_TM: for (int y = 0; y < 4; y++) { int left = d[y * AN_WP_ROW - 1]; for (int x = 0; x < 4; x++) AT(x, y) = an_wp_byte(left + top[x] - X); } break;
    case AN_WP_VE: { uint8_t v[4] = {AVG3(X, A, B), AVG3(A, B, C), AVG3(B, C, D), AVG3(C, D, E)}; for (int y = 0; y < 4; y++) memcpy(d + y * AN_WP_ROW, v, 4); break; }
    case AN_WP_HE: memset(d, AVG3(X, I, J), 4), memset(d + AN_WP_ROW, AVG3(I, J, K), 4), memset(d + 2 * AN_WP_ROW, AVG3(J, K, L), 4), memset(d + 3 * AN_WP_ROW, AVG3(K, L, L), 4); break;
    case AN_WP_RD:
      AT(0, 3) = AVG3(J, K, L), AT(1, 3) = AT(0, 2) = AVG3(I, J, K), AT(2, 3) = AT(1, 2) = AT(0, 1) = AVG3(X, I, J), AT(3, 3) = AT(2, 2) = AT(1, 1) = AT(0, 0) = AVG3(A, X, I);
      AT(3, 2) = AT(2, 1) = AT(1, 0) = AVG3(B, A, X), AT(3, 1) = AT(2, 0) = AVG3(C, B, A), AT(3, 0) = AVG3(D, C, B);
      break;
    case AN_WP_LD:
      AT(0, 0) = AVG3(A, B, C), AT(1, 0) = AT(0, 1) = AVG3(B, C, D), AT(2, 0) = AT(1, 1) = AT(0, 2) = AVG3(C, D, E), AT(3, 0) = AT(2, 1) = AT(1, 2) = AT(0, 3) = AVG3(D, E, F);
      AT(3, 1) = AT(2, 2) = AT(1, 3) = AVG3(E, F, G), AT(3, 2) = AT(2, 3) = AVG3(F, G, H), AT(3, 3) = AVG3(G, H, H);
      break;
    case AN_WP_VR:
      AT(0, 0) = AT(1, 2) = AVG2(X, A), AT(1, 0) = AT(2, 2) = AVG2(A, B), AT(2, 0) = AT(3, 2) = AVG2(B, C), AT(3, 0) = AVG2(C, D), AT(0, 3) = AVG3(K, J, I), AT(0, 2) = AVG3(J, I, X);
      AT(0, 1) = AT(1, 3) = AVG3(I, X, A), AT(1, 1) = AT(2, 3) = AVG3(X, A, B), AT(2, 1) = AT(3, 3) = AVG3(A, B, C), AT(3, 1) = AVG3(B, C, D);
      break;
    case AN_WP_VL:
      AT(0, 0) = AVG2(A, B), AT(1, 0) = AT(0, 2) = AVG2(B, C), AT(2, 0) = AT(1, 2) = AVG2(C, D), AT(3, 0) = AT(2, 2) = AVG2(D, E), AT(0, 1) = AVG3(A, B, C), AT(1, 1) = AT(0, 3) = AVG3(B, C, D);
      AT(2, 1) = AT(1, 3) = AVG3(C, D, E), AT(3, 1) = AT(2, 3) = AVG3(D, E, F), AT(3, 2) = AVG3(E, F, G), AT(3, 3) = AVG3(F, G, H);
      break;
    case AN_WP_HU:
      AT(0, 0) = AVG2(I, J), AT(2, 0) = AT(0, 1) = AVG2(J, K), AT(2, 1) = AT(0, 2) = AVG2(K, L), AT(1, 0) = AVG3(I, J, K), AT(3, 0) = AT(1, 1) = AVG3(J, K, L), AT(3, 1) = AT(1, 2) = AVG3(K, L, L);
      AT(3, 2) = AT(2, 2) = AT(0, 3) = AT(1, 3) = AT(2, 3) = AT(3, 3) = (uint8_t)L;
      break;
    case AN_WP_HD:
      AT(0, 0) = AT(2, 1) = AVG2(I, X), AT(0, 1) = AT(2, 2) = AVG2(J, I), AT(0, 2) = AT(2, 3) = AVG2(K, J), AT(0, 3) = AVG2(L, K), AT(3, 0) = AVG3(A, B, C), AT(2, 0) = AVG3(X, A, B);
      AT(1, 0) = AT(3, 1) = AVG3(I, X, A), AT(1, 1) = AT(3, 2) = AVG3(J, I, X), AT(1, 2) = AT(3, 3) = AVG3(K, J, I), AT(1, 3) = AVG3(L, K, J);
      break;
  }
#undef AT
}

static void an_wp_square(uint8_t *d, int n, int how, bool left, bool above) { // 16 x 16 of the light, or 8 x 8 of a colour
  const uint8_t *top = d - AN_WP_ROW;
  if (how == AN_WP_DC) {
    int sum = 0, v = 128;
    for (int i = 0; i < n; i++) sum += (above ? top[i] : 0) + (left ? d[i * AN_WP_ROW - 1] : 0);
    if (left || above) v = left && above ? (sum + n) / (2 * n) : (sum + n / 2) / n;
    for (int y = 0; y < n; y++) memset(d + y * AN_WP_ROW, v, (size_t)n);
  } else if (how == AN_WP_VE) for (int y = 0; y < n; y++) memcpy(d + y * AN_WP_ROW, top, (size_t)n);
  else if (how == AN_WP_HE) for (int y = 0; y < n; y++) memset(d + y * AN_WP_ROW, d[y * AN_WP_ROW - 1], (size_t)n);
  else for (int y = 0; y < n; y++) {
    uint8_t *row = d + y * AN_WP_ROW;
    int more = row[-1] - top[-1];
    for (int x = 0; x < n; x++) row[x] = an_wp_byte(top[x] + more);
  }
}

#define ONE(a) ((int)(((int64_t)(a) * 20091) >> 16) + (a))
#define TWO(a) (int)(((int64_t)(a) * 35468) >> 16)
static void an_wp_back(const int16_t *in, uint8_t *d) { // from waves to dots, on top of the guess
  int t[16];
  for (int i = 0; i < 4; i++) {
    int a = in[i] + in[8 + i], b = in[i] - in[8 + i], c = TWO(in[4 + i]) - ONE(in[12 + i]), e = ONE(in[4 + i]) + TWO(in[12 + i]);
    t[4 * i] = a + e, t[4 * i + 1] = b + c, t[4 * i + 2] = b - c, t[4 * i + 3] = a - e;
  }
  for (int i = 0; i < 4; i++, d += AN_WP_ROW) {
    int dc = t[i] + 4, a = dc + t[8 + i], b = dc - t[8 + i], c = TWO(t[4 + i]) - ONE(t[12 + i]), e = ONE(t[4 + i]) + TWO(t[12 + i]);
    d[0] = an_wp_byte(d[0] + ((a + e) >> 3)), d[1] = an_wp_byte(d[1] + ((b + c) >> 3)), d[2] = an_wp_byte(d[2] + ((b - c) >> 3)), d[3] = an_wp_byte(d[3] + ((a - e) >> 3));
  }
}
#undef ONE
#undef TWO

static void an_wp_back_means(const int16_t *in, int16_t *out) { // the 16 means of a square have waves of their own
  int t[16];
  for (int i = 0; i < 4; i++) {
    int a = in[i] + in[12 + i], b = in[4 + i] + in[8 + i], c = in[4 + i] - in[8 + i], d = in[i] - in[12 + i];
    t[i] = a + b, t[8 + i] = a - b, t[4 + i] = d + c, t[12 + i] = d - c;
  }
  for (int i = 0; i < 4; i++, out += 64) {
    int dc = t[4 * i] + 3, a = dc + t[4 * i + 3], b = t[4 * i + 1] + t[4 * i + 2], c = t[4 * i + 1] - t[4 * i + 2], d = dc - t[4 * i + 3];
    out[0] = (int16_t)((a + b) >> 3), out[16] = (int16_t)((d + c) >> 3), out[32] = (int16_t)((a - b) >> 3), out[48] = (int16_t)((d - c) >> 3);
  }
}

typedef struct { int y1[2], y2[2], uv[2]; } an_wp_steps; // the first wave, and the others
static an_wp_steps an_wp_steps_of(int q, const int8_t *more) { // more: y1 dc, y2 dc, y2 ac, uv dc, uv ac
  an_wp_steps s = {{an_wp_dc[an_wp_clip(q + more[0], 127)], an_wp_ac[an_wp_clip(q, 127)]}, {an_wp_dc[an_wp_clip(q + more[1], 127)] * 2, an_wp_ac[an_wp_clip(q + more[2], 127)] * 155 / 100},
    {an_wp_dc[an_wp_clip(q + more[3], 117)], an_wp_ac[an_wp_clip(q + more[4], 127)]}};
  if (s.y2[1] < 8) s.y2[1] = 8;
  return s;
}

// ---------- VP8: bits with a chance ----------

typedef struct { const uint8_t *p, *end; uint64_t v; uint32_t range; int bits; } an_wp_bits;

static void an_wp_bits_start(an_wp_bits *b, const uint8_t *p, const uint8_t *end) { *b = (an_wp_bits){.p = p, .end = end, .range = 255, .bits = -8}; }
static inline int an_wp_bit(an_wp_bits *b, int chance) {
  while (b->bits < 0) { // after the end come zeros
    if (b->end - b->p >= 4) b->v = b->v << 32 | (uint32_t)b->p[0] << 24 | (uint32_t)b->p[1] << 16 | (uint32_t)b->p[2] << 8 | b->p[3], b->p += 4, b->bits += 32;
    else b->v = b->v << 8 | (b->p < b->end ? *b->p++ : 0), b->bits += 8;
  }
  uint32_t split = 1 + (((b->range - 1) * (uint32_t)chance) >> 8);
  uint64_t big = (uint64_t)split << b->bits;
  int bit = b->v >= big;
  if (bit) b->range -= split, b->v -= big;
  else b->range = split;
  int shift = __builtin_clz(b->range) - 24;
  b->range <<= shift, b->bits -= shift;
  return bit;
}
static int an_wp_value(an_wp_bits *b, int n) { int v = 0; while (n--) v = v << 1 | an_wp_bit(b, 128); return v; }
static int an_wp_signed(an_wp_bits *b, int n) { int v = an_wp_value(b, n); return an_wp_bit(b, 128) ? -v : v; }
static int an_wp_maybe(an_wp_bits *b, int n) { return an_wp_bit(b, 128) ? an_wp_signed(b, n) : 0; }

// The waves of one block of 4 x 4 dots. Gives the place after the last one.
static int an_wp_waves(an_wp_bits *b, const uint8_t chances[8][3][11], int beside, const int *step, int n, int16_t *out) {
  const uint8_t *p = chances[an_wp_bands[n]][beside];
  for (; n < 16; n++) {
    if (!an_wp_bit(b, p[0])) return n;
    while (!an_wp_bit(b, p[1])) {
      p = chances[an_wp_bands[++n]][0];
      if (n == 16) return 16;
    }
    int v = 1;
    if (an_wp_bit(b, p[2])) {
      if (!an_wp_bit(b, p[3])) v = !an_wp_bit(b, p[4]) ? 2 : 3 + an_wp_bit(b, p[5]);
      else if (!an_wp_bit(b, p[6])) {
        if (!an_wp_bit(b, p[7])) v = 5 + an_wp_bit(b, 159);
        else v = 7 + 2 * an_wp_bit(b, 165), v += an_wp_bit(b, 145);
      } else {
        int high = an_wp_bit(b, p[8]), kind = 2 * high + an_wp_bit(b, p[9 + high]);
        v = 0;
        for (const uint8_t *c = an_wp_cats[kind]; *c; c++) v += v + an_wp_bit(b, *c);
        v += 3 + (8 << kind);
      }
      p = chances[an_wp_bands[n + 1]][2];
    } else p = chances[an_wp_bands[n + 1]][1];
    out[an_wp_zigzag[n]] = (int16_t)((an_wp_bit(b, 128) ? -v : v) * step[n > 0]);
  }
  return 16;
}

// ---------- VP8: making the lines between the blocks soft ----------

static inline int an_wp_far(int a, int b) { return a > b ? a - b : b - a; }
static inline int an_wp_s8(int v) { return v < -128 ? -128 : v > 127 ? 127 : v; }
static inline int an_wp_s5(int v) { return v < -16 ? -16 : v > 15 ? 15 : v; }

static inline void an_wp_soft2(uint8_t *p, int s) {
  int p1 = p[-2 * s], p0 = p[-s], q0 = p[0], q1 = p[s], a = 3 * (q0 - p0) + an_wp_s8(p1 - q1);
  p[-s] = an_wp_byte(p0 + an_wp_s5((a + 3) >> 3)), p[0] = an_wp_byte(q0 - an_wp_s5((a + 4) >> 3));
}
static void an_wp_edge_simple(uint8_t *p, int across, int along, int limit) {
  for (int i = 0; i < 16; i++, p += along) if (4 * an_wp_far(p[-across], p[0]) + an_wp_far(p[-2 * across], p[across]) <= 2 * limit + 1) an_wp_soft2(p, across);
}
static void an_wp_edge(uint8_t *p, int s, int along, int count, int limit, int inside, int high, bool inner) {
  limit = 2 * limit + 1;
  for (int i = 0; i < count; i++, p += along) {
    int p3 = p[-4 * s], p2 = p[-3 * s], p1 = p[-2 * s], p0 = p[-s], q0 = p[0], q1 = p[s], q2 = p[2 * s], q3 = p[3 * s];
    if (4 * an_wp_far(p0, q0) + an_wp_far(p1, q1) > limit || an_wp_far(p3, p2) > inside || an_wp_far(p2, p1) > inside || an_wp_far(p1, p0) > inside || an_wp_far(q3, q2) > inside || an_wp_far(q2, q1) > inside || an_wp_far(q1, q0) > inside) continue;
    if (an_wp_far(p1, p0) > high || an_wp_far(q1, q0) > high) an_wp_soft2(p, s);
    else if (inner) {
      int a = 3 * (q0 - p0), a1 = an_wp_s5((a + 4) >> 3), a2 = an_wp_s5((a + 3) >> 3), a3 = (a1 + 1) >> 1;
      p[-2 * s] = an_wp_byte(p1 + a3), p[-s] = an_wp_byte(p0 + a2), p[0] = an_wp_byte(q0 - a1), p[s] = an_wp_byte(q1 - a3);
    } else {
      int a = an_wp_s8(3 * (q0 - p0) + an_wp_s8(p1 - q1)), a1 = (27 * a + 63) >> 7, a2 = (18 * a + 63) >> 7, a3 = (9 * a + 63) >> 7;
      p[-3 * s] = an_wp_byte(p2 + a3), p[-2 * s] = an_wp_byte(p1 + a2), p[-s] = an_wp_byte(p0 + a1), p[0] = an_wp_byte(q0 - a1), p[s] = an_wp_byte(q1 - a2), p[2 * s] = an_wp_byte(q2 - a3);
    }
  }
}

// ---------- VP8: a picture ----------

typedef struct { uint8_t limit, inside, high, inner; } an_wp_soft;
typedef struct { uint8_t y[4], u[2], v[2], mean; } an_wp_near_waves; // were there waves in the blocks beside?

static an_wp_result an_wp_size_loss(const uint8_t *p, int64_t len, uint32_t *w, uint32_t *h) {
  if (len < 10 || (p[0] & 1) || !(p[0] & 16) || p[3] != 0x9D || p[4] != 1 || p[5] != 0x2A) return AN_WP_BROKEN;
  *w = (uint32_t)(p[6] | p[7] << 8) & 0x3FFF, *h = (uint32_t)(p[8] | p[9] << 8) & 0x3FFF;
  return *w && *h && ((p[0] >> 1) & 7) <= 3 ? AN_WP_GOOD : AN_WP_BROKEN;
}

static inline uint32_t an_wp_color(int y, int u, int v) { // to blue, green, red, all
  int r = ((y * 19077) >> 8) + ((v * 26149) >> 8) - 14234, g = ((y * 19077) >> 8) - ((u * 6419) >> 8) - ((v * 13320) >> 8) + 8708, b = ((y * 19077) >> 8) + ((u * 33050) >> 8) - 17685;
  return 0xFF000000u | (uint32_t)an_wp_byte(r >> 6) << 16 | (uint32_t)an_wp_byte(g >> 6) << 8 | an_wp_byte(b >> 6);
}

// One line of dots. `near` is the line of colours that is closest to it, and `away` is the one on the other side.
static void an_wp_line(const uint8_t *y, const uint8_t *near_u, const uint8_t *near_v, const uint8_t *far_u, const uint8_t *far_v, uint32_t *out, int w) {
  for (int x = 0; x < w; x++) {
    int c = x >> 1, d = x & 1 ? c + 1 : c - 1;
    if (!x || (x == w - 1 && (x & 1))) { // at the sides there is only one column of colours
      out[x] = an_wp_color(y[x], (3 * near_u[c] + far_u[c] + 2) >> 2, (3 * near_v[c] + far_v[c] + 2) >> 2);
      continue;
    }
    int u = near_u[c] + near_u[d] + far_u[c] + far_u[d] + 8, v = near_v[c] + near_v[d] + far_v[c] + far_v[d] + 8;
    u = (((u + 2 * (near_u[d] + far_u[c])) >> 3) + near_u[c]) >> 1, v = (((v + 2 * (near_v[d] + far_v[c])) >> 3) + near_v[c]) >> 1;
    out[x] = an_wp_color(y[x], u, v);
  }
}

// Puts the dots above and at the left of a square around the small picture. Outside of the picture they are 127 and 129.
static void an_wp_around(uint8_t *sy, uint8_t *su, uint8_t *sv, const uint8_t *py, const uint8_t *pu, const uint8_t *pv, int row_y, int row_c, int mx, int my, bool last) {
  for (int i = 0; i < 16; i++) sy[i * AN_WP_ROW - 1] = mx ? py[i * row_y - 1] : 129;
  for (int i = 0; i < 8; i++) su[i * AN_WP_ROW - 1] = mx ? pu[i * row_c - 1] : 129, sv[i * AN_WP_ROW - 1] = mx ? pv[i * row_c - 1] : 129;
  int corner = !my ? 127 : 129;
  sy[-AN_WP_ROW - 1] = my && mx ? py[-row_y - 1] : (uint8_t)corner, su[-AN_WP_ROW - 1] = my && mx ? pu[-row_c - 1] : (uint8_t)corner, sv[-AN_WP_ROW - 1] = my && mx ? pv[-row_c - 1] : (uint8_t)corner;
  if (my) {
    memcpy(sy - AN_WP_ROW, py - row_y, 16), memcpy(su - AN_WP_ROW, pu - row_c, 8), memcpy(sv - AN_WP_ROW, pv - row_c, 8);
    if (!last) memcpy(sy - AN_WP_ROW + 16, py - row_y + 16, 4);
    else memset(sy - AN_WP_ROW + 16, py[-row_y + 15], 4);
  } else memset(sy - AN_WP_ROW, 127, 20), memset(su - AN_WP_ROW, 127, 8), memset(sv - AN_WP_ROW, 127, 8);
}

static an_wp_result an_wp_read_loss(const uint8_t *p, int64_t len, uint32_t want_w, uint32_t want_h, uint32_t *out) {
  uint32_t w, h;
  if (an_wp_size_loss(p, len, &w, &h) != AN_WP_GOOD || w != want_w || h != want_h) return AN_WP_BROKEN;
  int64_t first = (p[0] | p[1] << 8 | p[2] << 16) >> 5;
  const uint8_t *end = p + len;
  p += 10;
  if (first > end - p) return AN_WP_BROKEN;
  an_wp_bits b, parts[8];
  an_wp_bits_start(&b, p, p + first);
  p += first;
  an_wp_value(&b, 2);
  bool zones = an_wp_bit(&b, 128), zone_map = false, exact = false;
  int zone_q[4] = {0}, zone_soft[4] = {0};
  uint8_t zone_chance[3] = {255, 255, 255};
  if (zones) {
    zone_map = an_wp_bit(&b, 128);
    if (an_wp_bit(&b, 128)) {
      exact = an_wp_bit(&b, 128);
      for (int i = 0; i < 4; i++) zone_q[i] = an_wp_maybe(&b, 7);
      for (int i = 0; i < 4; i++) zone_soft[i] = an_wp_maybe(&b, 6);
    }
    if (zone_map) for (int i = 0; i < 3; i++) if (an_wp_bit(&b, 128)) zone_chance[i] = (uint8_t)an_wp_value(&b, 8);
  }
  bool simple = an_wp_bit(&b, 128);
  int soft = an_wp_value(&b, 6), sharp = an_wp_value(&b, 3), soft_square = 0, soft_small = 0;
  bool soft_more = an_wp_bit(&b, 128);
  if (soft_more && an_wp_bit(&b, 128)) {
    for (int i = 0; i < 4; i++) if (an_wp_bit(&b, 128)) { int v = an_wp_signed(&b, 6); if (!i) soft_square = v; }
    for (int i = 0; i < 4; i++) if (an_wp_bit(&b, 128)) { int v = an_wp_signed(&b, 6); if (!i) soft_small = v; }
  }
  int part_count = 1 << an_wp_value(&b, 2);
  if (end - p < 3 * (part_count - 1)) return AN_WP_BROKEN;
  const uint8_t *sizes = p;
  p += 3 * (part_count - 1);
  for (int i = 0; i < part_count; i++, sizes += 3) {
    int64_t size = i < part_count - 1 ? (sizes[0] | sizes[1] << 8 | sizes[2] << 16) : end - p;
    if (size > end - p) size = end - p;
    an_wp_bits_start(&parts[i], p, p + size);
    p += size;
  }
  int q = an_wp_value(&b, 7);
  int8_t more[5];
  for (int i = 0; i < 5; i++) more[i] = (int8_t)an_wp_maybe(&b, 4);
  an_wp_steps steps[4];
  for (int i = 0; i < 4; i++) steps[i] = an_wp_steps_of(an_wp_clip(zones ? zone_q[i] + (exact ? 0 : q) : q, 127), more);
  an_wp_bit(&b, 128);
  uint8_t chances[4][8][3][11];
  memcpy(chances, an_wp_coeffs, sizeof chances);
  for (int i = 0; i < 4 * 8 * 3 * 11; i++) if (an_wp_bit(&b, ((const uint8_t *)an_wp_updates)[i])) ((uint8_t *)chances)[i] = (uint8_t)an_wp_value(&b, 8);
  bool skips = an_wp_bit(&b, 128);
  int skip_chance = skips ? an_wp_value(&b, 8) : 0;

  int wide = (int)(w + 15) / 16, high = (int)(h + 15) / 16, row_y = wide * 16, row_c = wide * 8;
  size_t dots = (size_t)row_y * (size_t)high * 16;
  uint8_t *y_all = malloc(dots + dots / 2), *u_all, *v_all, *modes = calloc((size_t)wide, 4);
  an_wp_soft *softs = calloc((size_t)wide * (size_t)high, sizeof *softs);
  an_wp_near_waves *above = calloc((size_t)wide, sizeof *above);
  if (!y_all || !softs || !above || !modes) return free(y_all), free(softs), free(above), free(modes), AN_WP_MEMORY;
  u_all = y_all + dots, v_all = u_all + dots / 4;
  uint8_t tiny[AN_WP_ROW * 27];
  uint8_t *const sy = tiny + AN_WP_ROW + 8, *const su = tiny + 18 * AN_WP_ROW + 4, *const sv = su + 16;
  for (int my = 0; my < high; my++) {
    an_wp_near_waves left = {0};
    uint8_t left_modes[4] = {0};
    an_wp_bits *in = &parts[my & (part_count - 1)];
    for (int mx = 0; mx < wide; mx++) {
      // how the square is guessed
      int zone = !zone_map ? 0 : an_wp_bit(&b, zone_chance[0]) ? 2 + an_wp_bit(&b, zone_chance[2]) : an_wp_bit(&b, zone_chance[1]), how_y = 0;
      bool skip = skips && an_wp_bit(&b, skip_chance), blocks = !an_wp_bit(&b, 145);
      uint8_t how[16], *top_modes = modes + 4 * mx;
      if (!blocks) {
        how_y = an_wp_bit(&b, 156) ? (an_wp_bit(&b, 128) ? AN_WP_TM : AN_WP_HE) : an_wp_bit(&b, 163) ? AN_WP_VE : AN_WP_DC;
        memset(top_modes, how_y, 4), memset(left_modes, how_y, 4);
      } else for (int i = 0; i < 16; i++) {
        const uint8_t *chance = an_wp_parts[top_modes[i & 3]][left_modes[i >> 2]];
        int at = an_wp_tree[an_wp_bit(&b, chance[0])];
        while (at > 0) at = an_wp_tree[2 * at + an_wp_bit(&b, chance[at])];
        how[i] = top_modes[i & 3] = left_modes[i >> 2] = (uint8_t)-at;
      }
      int how_c = !an_wp_bit(&b, 142) ? AN_WP_DC : !an_wp_bit(&b, 114) ? AN_WP_VE : an_wp_bit(&b, 183) ? AN_WP_TM : AN_WP_HE;
      // its waves
      int16_t waves[24 * 16] = {0};
      bool any = false;
      an_wp_near_waves *up = &above[mx];
      const an_wp_steps *s = &steps[zone];
      if (!skip) {
        int kind = 3, from = 0;
        if (!blocks) {
          int16_t means[16] = {0};
          int n = an_wp_waves(in, chances[1], up->mean + left.mean, s->y2, 0, means);
          up->mean = left.mean = n > 0;
          any |= n > 0;
          if (n > 0) an_wp_back_means(means, waves);
          kind = 0, from = 1;
        }
        for (int i = 0; i < 16; i++) {
          int n = an_wp_waves(in, chances[kind], up->y[i & 3] + left.y[i >> 2], s->y1, from, waves + 16 * i);
          up->y[i & 3] = left.y[i >> 2] = n > from;
          any |= n > from;
        }
        for (int i = 0; i < 8; i++) {
          uint8_t *t = i < 4 ? up->u : up->v, *l = i < 4 ? left.u : left.v;
          int n = an_wp_waves(in, chances[2], t[i & 1] + l[i >> 1 & 1], s->uv, 0, waves + 16 * (16 + i));
          t[i & 1] = l[i >> 1 & 1] = n > 0;
          any |= n > 0;
        }
      } else {
        uint8_t up_mean = up->mean, left_mean = left.mean;
        *up = left = (an_wp_near_waves){0};
        if (blocks) up->mean = up_mean, left.mean = left_mean;
      }
      // the dots around it, then the square itself
      uint8_t *py = y_all + my * 16 * row_y + mx * 16, *pu = u_all + my * 8 * row_c + mx * 8, *pv = v_all + my * 8 * row_c + mx * 8;
      an_wp_around(sy, su, sv, py, pu, pv, row_y, row_c, mx, my, mx == wide - 1);
      if (!blocks) an_wp_square(sy, 16, how_y, mx, my);
      else for (int i = 1; i < 4; i++) memcpy(sy + (4 * i - 1) * AN_WP_ROW + 16, sy - AN_WP_ROW + 16, 4);
      for (int i = 0; i < 16; i++) {
        uint8_t *d = sy + (i >> 2) * 4 * AN_WP_ROW + (i & 3) * 4;
        if (blocks) an_wp_small(d, how[i]);
        if (any) an_wp_back(waves + 16 * i, d);
      }
      an_wp_square(su, 8, how_c, mx, my), an_wp_square(sv, 8, how_c, mx, my);
      for (int i = 0; any && i < 8; i++) an_wp_back(waves + 16 * (16 + i), (i < 4 ? su : sv) + (i >> 1 & 1) * 4 * AN_WP_ROW + (i & 1) * 4);
      for (int i = 0; i < 16; i++) memcpy(py + i * row_y, sy + i * AN_WP_ROW, 16);
      for (int i = 0; i < 8; i++) memcpy(pu + i * row_c, su + i * AN_WP_ROW, 8), memcpy(pv + i * row_c, sv + i * AN_WP_ROW, 8);
      int level = zones ? zone_soft[zone] + (exact ? 0 : soft) : soft;
      if (soft_more) level += soft_square + (blocks ? soft_small : 0);
      level = soft ? an_wp_clip(level, 63) : 0;
      if (level) {
        int inside = level;
        if (sharp) inside >>= sharp > 4 ? 2 : 1, inside = inside > 9 - sharp ? 9 - sharp : inside;
        if (inside < 1) inside = 1;
        softs[my * wide + mx] = (an_wp_soft){(uint8_t)(2 * level + inside), (uint8_t)inside, level >= 40 ? 2 : level >= 15, blocks || any};
      }
    }
  }
  for (int my = 0; my < high; my++) for (int mx = 0; mx < wide; mx++) { // only after the whole picture: the guesses use the dots as they were
    an_wp_soft s = softs[my * wide + mx];
    if (!s.limit) continue;
    uint8_t *py = y_all + my * 16 * row_y + mx * 16, *pu = u_all + my * 8 * row_c + mx * 8, *pv = v_all + my * 8 * row_c + mx * 8;
    if (simple) {
      if (mx) an_wp_edge_simple(py, 1, row_y, s.limit + 4);
      for (int i = 4; s.inner && i < 16; i += 4) an_wp_edge_simple(py + i, 1, row_y, s.limit);
      if (my) an_wp_edge_simple(py, row_y, 1, s.limit + 4);
      for (int i = 4; s.inner && i < 16; i += 4) an_wp_edge_simple(py + i * row_y, row_y, 1, s.limit);
      continue;
    }
    if (mx) an_wp_edge(py, 1, row_y, 16, s.limit + 4, s.inside, s.high, false), an_wp_edge(pu, 1, row_c, 8, s.limit + 4, s.inside, s.high, false), an_wp_edge(pv, 1, row_c, 8, s.limit + 4, s.inside, s.high, false);
    if (s.inner) {
      for (int i = 4; i < 16; i += 4) an_wp_edge(py + i, 1, row_y, 16, s.limit, s.inside, s.high, true);
      an_wp_edge(pu + 4, 1, row_c, 8, s.limit, s.inside, s.high, true), an_wp_edge(pv + 4, 1, row_c, 8, s.limit, s.inside, s.high, true);
    }
    if (my) an_wp_edge(py, row_y, 1, 16, s.limit + 4, s.inside, s.high, false), an_wp_edge(pu, row_c, 1, 8, s.limit + 4, s.inside, s.high, false), an_wp_edge(pv, row_c, 1, 8, s.limit + 4, s.inside, s.high, false);
    if (s.inner) {
      for (int i = 4; i < 16; i += 4) an_wp_edge(py + i * row_y, row_y, 1, 16, s.limit, s.inside, s.high, true);
      an_wp_edge(pu + 4 * row_c, row_c, 1, 8, s.limit, s.inside, s.high, true), an_wp_edge(pv + 4 * row_c, row_c, 1, 8, s.limit, s.inside, s.high, true);
    }
  }
  for (int y = 0; y < (int)h; y++) {
    int c = y >> 1, d = y & 1 ? c + 1 : c - 1;
    if (d < 0 || d >= ((int)h + 1) / 2) d = c;
    an_wp_line(y_all + y * row_y, u_all + c * row_c, v_all + c * row_c, u_all + d * row_c, v_all + d * row_c, out + (size_t)y * w, (int)w);
  }
  free(y_all), free(softs), free(above), free(modes);
  return AN_WP_GOOD;
}

// ---------- VP8L: exact pictures ----------

typedef struct { const uint8_t *p; int64_t len, at; uint64_t v; int bits; bool past; } an_wp_flow; // the lowest bit comes first

static uint32_t an_wp_take(an_wp_flow *f, int n) { // at most 24
  while (f->bits < n) {
    if (f->at >= f->len) f->past = true;
    f->v |= (uint64_t)(f->at < f->len ? f->p[f->at++] : 0) << f->bits, f->bits += 8;
  }
  uint32_t v = (uint32_t)(f->v & ((1u << n) - 1));
  f->v >>= n, f->bits -= n;
  return v;
}

typedef struct { // the words of a tree: short ones are found with one look
  uint16_t fast[256];   // the sign * 16 + how many bits. 0: longer than 8 bits
  uint16_t count[16];
  uint16_t *signs;      // in the order of their words
  int single;           // the only sign, which needs no bits. Else -1
} an_wp_words;

static an_wp_result an_wp_words_make(an_wp_words *t, const uint8_t *sizes, int n, int64_t *room) {
  int used = 0, last = 0, next[16] = {0}, code = 0;
  memset(t, 0, sizeof *t);
  t->single = -1;
  for (int i = 0; i < n; i++) if (sizes[i]) t->count[sizes[i]]++, used++, last = i;
  if (!used) return AN_WP_BROKEN;
  if (used == 1) return t->single = last, AN_WP_GOOD;
  int left = 1;
  for (int k = 1; k < 16; k++) if ((left = 2 * left - t->count[k]) < 0) return AN_WP_BROKEN;
  if (left) return AN_WP_BROKEN;
  if ((*room -= used * 2) < 0 || !(t->signs = malloc((size_t)used * sizeof *t->signs))) return AN_WP_MEMORY;
  for (int k = 1; k < 16; k++) next[k] = next[k - 1] + (k > 1 ? t->count[k - 1] : 0);
  int start[16] = {0};
  for (int k = 1; k < 16; k++) start[k] = next[k];
  for (int i = 0; i < n; i++) if (sizes[i]) t->signs[next[sizes[i]]++] = (uint16_t)i;
  for (int k = 1; k <= 8; k++, code <<= 1) for (int i = 0; i < t->count[k]; i++, code++) {
    int turned = 0;
    for (int c = 0; c < k; c++) turned |= (code >> c & 1) << (k - 1 - c);
    for (int at = turned; at < 256; at += 1 << k) t->fast[at] = (uint16_t)(t->signs[start[k] + i] << 4 | k);
  }
  return AN_WP_GOOD;
}

static inline int an_wp_word(an_wp_flow *f, const an_wp_words *t) {
  if (t->single >= 0) return t->single;
  while (f->bits < 15) { // more bits than there are is only wrong when they are used
    if (f->at + 4 <= f->len && f->bits <= 32) f->v |= (uint64_t)((uint32_t)f->p[f->at] | (uint32_t)f->p[f->at + 1] << 8 | (uint32_t)f->p[f->at + 2] << 16 | (uint32_t)f->p[f->at + 3] << 24) << f->bits, f->at += 4, f->bits += 32;
    else {
      f->v |= (uint64_t)(f->at < f->len ? f->p[f->at] : 0) << f->bits, f->bits += 8;
      if (++f->at > f->len + 8) f->past = true;
    }
  }
  int quick = t->fast[f->v & 255];
  if (quick) return f->v >>= quick & 15, f->bits -= quick & 15, quick >> 4;
  int code = 0, first = 0, at = 0;
  for (int k = 1; k < 16; k++) {
    code |= (int)(f->v >> (k - 1) & 1);
    int n = t->count[k];
    if (code - n < first) return f->v >>= k, f->bits -= k, t->signs[at + code - first];
    at += n, first = (first + n) << 1, code <<= 1;
  }
  f->past = true;
  return 0;
}

static an_wp_result an_wp_words_read(an_wp_flow *f, an_wp_words *t, int n, uint8_t *sizes, int64_t *room) {
  memset(sizes, 0, (size_t)n);
  if (an_wp_take(f, 1)) { // one or two signs
    bool two = an_wp_take(f, 1), wide = an_wp_take(f, 1);
    int a = (int)an_wp_take(f, wide ? 8 : 1), b = two ? (int)an_wp_take(f, 8) : a;
    if (a >= n || b >= n) return AN_WP_BROKEN;
    sizes[a] = sizes[b] = 1;
    return an_wp_words_make(t, sizes, n, room);
  }
  static const uint8_t order[19] = {17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
  uint8_t outer[19] = {0};
  int count = (int)an_wp_take(f, 4) + 4, most = n, before = 8;
  for (int i = 0; i < count; i++) outer[order[i]] = (uint8_t)an_wp_take(f, 3);
  an_wp_words sizer;
  an_wp_result r = an_wp_words_make(&sizer, outer, 19, room);
  if (r != AN_WP_GOOD) return r;
  if (an_wp_take(f, 1)) {
    int bits = 2 + 2 * (int)an_wp_take(f, 3);
    most = 2 + (int)an_wp_take(f, bits);
    if (most > n) r = AN_WP_BROKEN;
  }
  for (int i = 0; r == AN_WP_GOOD && i < n && most--;) {
    int k = an_wp_word(f, &sizer);
    if (f->past) r = AN_WP_BROKEN;
    if (k < 16) { sizes[i++] = (uint8_t)k; if (k) before = k; continue; }
    int again = k == 16 ? 3 + (int)an_wp_take(f, 2) : k == 17 ? 3 + (int)an_wp_take(f, 3) : 11 + (int)an_wp_take(f, 7);
    if (i + again > n) r = AN_WP_BROKEN;
    else while (again--) sizes[i++] = (uint8_t)(k == 16 ? before : 0);
  }
  free(sizer.signs);
  return r == AN_WP_GOOD ? an_wp_words_make(t, sizes, n, room) : r;
}

static int64_t an_wp_length(an_wp_flow *f, int sign) {
  if (sign < 4) return sign + 1;
  int more = (sign - 2) >> 1;
  return ((int64_t)(2 + (sign & 1)) << more) + an_wp_take(f, more) + 1;
}

static void an_wp_groups_free(an_wp_words *all, int64_t count) {
  for (int64_t i = 0; all && i < count * 5; i++) free(all[i].signs);
  free(all);
}

// Dots, or numbers that are kept as dots. `room` is the memory for trees that is left.
static an_wp_result an_wp_dots(an_wp_flow *f, int w, int h, bool whole, uint32_t *out, int64_t *room) {
  int cache_bits = 0, tile = 0, tiles = 0;
  if (an_wp_take(f, 1) && ((cache_bits = (int)an_wp_take(f, 4)) < 1 || cache_bits > 11)) return AN_WP_BROKEN;
  uint32_t *map = NULL, cache[2048] = {0};
  int64_t groups = 1, total = (int64_t)w * h, at = 0;
  an_wp_result r = AN_WP_GOOD;
  if (whole && an_wp_take(f, 1)) {
    tile = (int)an_wp_take(f, 3) + 2, tiles = (w + (1 << tile) - 1) >> tile;
    int down = (h + (1 << tile) - 1) >> tile;
    if (!(map = malloc((size_t)tiles * (size_t)down * sizeof *map))) return AN_WP_MEMORY;
    r = an_wp_dots(f, tiles, down, false, map, room);
    for (int64_t i = 0; r == AN_WP_GOOD && i < (int64_t)tiles * down; i++) if ((map[i] = map[i] >> 8 & 0xFFFF) >= groups) groups = (int64_t)map[i] + 1;
  }
  an_wp_words *all = NULL;
  uint8_t *sizes = malloc(256 + 24 + 2048);
  if (r == AN_WP_GOOD && ((*room -= groups * 5 * (int64_t)sizeof *all) < 0 || !sizes || !(all = calloc((size_t)groups * 5, sizeof *all)))) r = AN_WP_MEMORY;
  for (int64_t i = 0; r == AN_WP_GOOD && i < groups * 5; i++) {
    int kind = (int)(i % 5);
    r = an_wp_words_read(f, &all[i], kind == 0 ? 280 + (cache_bits ? 1 << cache_bits : 0) : kind == 4 ? 40 : 256, sizes, room);
    if (r == AN_WP_GOOD && f->past) r = AN_WP_BROKEN;
  }
  free(sizes);
  const an_wp_words *t = all;
  int x = 0, y = 0;
  while (r == AN_WP_GOOD && at < total) {
    if (map && !(x & ((1 << tile) - 1))) t = all + 5 * map[(y >> tile) * tiles + (x >> tile)];
    int sign = an_wp_word(f, &t[0]);
    if (sign < 256) {
      uint32_t c = (uint32_t)sign << 8;
      c |= (uint32_t)an_wp_word(f, &t[1]) << 16, c |= (uint32_t)an_wp_word(f, &t[2]), c |= (uint32_t)an_wp_word(f, &t[3]) << 24;
      out[at++] = c;
      if (cache_bits) cache[(0x1E35A7BDu * c) >> (32 - cache_bits)] = c;
      if (++x == w) x = 0, y++;
    } else if (sign < 280) {
      int64_t n = an_wp_length(f, sign - 256), away = an_wp_length(f, an_wp_word(f, &t[4]));
      if (away > 120) away -= 120;
      else {
        int place = an_wp_near[away - 1];
        away = (int64_t)(place >> 4) * w + 8 - (place & 15);
        if (away < 1) away = 1;
      }
      if (away > at || n > total - at) { r = AN_WP_BROKEN; break; }
      for (int64_t i = 0; i < n; i++, at++) {
        out[at] = out[at - away];
        if (cache_bits) cache[(0x1E35A7BDu * out[at]) >> (32 - cache_bits)] = out[at];
      }
      y = (int)(at / w), x = (int)(at % w);
      if (map && at < total) t = all + 5 * map[(y >> tile) * tiles + (x >> tile)];
    } else {
      out[at] = cache[sign - 280], at++; // it is in the cache already
      if (++x == w) x = 0, y++;
    }
    if (f->past) r = AN_WP_BROKEN;
  }
  an_wp_groups_free(all, groups), free(map);
  return r;
}

static inline uint32_t an_wp_add(uint32_t a, uint32_t b) { return (((a & 0xFF00FF00u) + (b & 0xFF00FF00u)) & 0xFF00FF00u) | (((a & 0xFF00FFu) + (b & 0xFF00FFu)) & 0xFF00FFu); }
static inline uint32_t an_wp_mean(uint32_t a, uint32_t b) { return (((a ^ b) & 0xFEFEFEFEu) >> 1) + (a & b); }
static uint32_t an_wp_guess(int how, uint32_t l, uint32_t t, uint32_t tr, uint32_t tl) {
  uint32_t v = 0;
  int away = 0;
  switch (how) {
    case 1: return l;
    case 2: return t;
    case 3: return tr;
    case 4: return tl;
    case 5: return an_wp_mean(an_wp_mean(l, tr), t);
    case 6: return an_wp_mean(l, tl);
    case 7: return an_wp_mean(l, t);
    case 8: return an_wp_mean(tl, t);
    case 9: return an_wp_mean(t, tr);
    case 10: return an_wp_mean(an_wp_mean(l, tl), an_wp_mean(t, tr));
    case 11:
      for (int k = 0; k < 32; k += 8) away += an_wp_far(l >> k & 255, tl >> k & 255) - an_wp_far(t >> k & 255, tl >> k & 255);
      return away <= 0 ? t : l;
    case 12: for (int k = 0; k < 32; k += 8) v |= (uint32_t)an_wp_byte((int)(l >> k & 255) + (int)(t >> k & 255) - (int)(tl >> k & 255)) << k; return v;
    case 13: {
      uint32_t m = an_wp_mean(l, t);
      for (int k = 0; k < 32; k += 8) { int a = m >> k & 255, c = tl >> k & 255; v |= (uint32_t)an_wp_byte(a + (a - c) / 2) << k; }
      return v;
    }
  }
  return 0xFF000000u;
}

typedef struct { int kind, bits, w; uint32_t *data; } an_wp_change;

// After the head. `out` has room for w x h dots.
static an_wp_result an_wp_read_exact(const uint8_t *p, int64_t len, int w, int h, uint32_t *out) {
  an_wp_flow f = {.p = p, .len = len};
  an_wp_change all[4];
  int count = 0, now = w, seen = 0;
  int64_t room = AN_WP_TREES;
  an_wp_result r = AN_WP_GOOD;
  while (r == AN_WP_GOOD && an_wp_take(&f, 1)) {
    an_wp_change c = {.kind = (int)an_wp_take(&f, 2), .w = now};
    if (seen >> c.kind & 1) { r = AN_WP_BROKEN; break; }
    seen |= 1 << c.kind;
    if (c.kind < 2) {
      c.bits = (int)an_wp_take(&f, 3) + 2;
      int cw = (now + (1 << c.bits) - 1) >> c.bits, ch = (h + (1 << c.bits) - 1) >> c.bits;
      if (!(c.data = malloc((size_t)cw * (size_t)ch * 4))) r = AN_WP_MEMORY;
      else r = an_wp_dots(&f, cw, ch, false, c.data, &room);
    } else if (c.kind == 3) {
      int n = (int)an_wp_take(&f, 8) + 1;
      c.bits = n > 16 ? 0 : n > 4 ? 1 : n > 2 ? 2 : 3;
      if (!(c.data = calloc(256, 4))) r = AN_WP_MEMORY;
      else r = an_wp_dots(&f, n, 1, false, c.data, &room);
      for (int i = 1; r == AN_WP_GOOD && i < n; i++) c.data[i] = an_wp_add(c.data[i], c.data[i - 1]);
      now = (now + (1 << c.bits) - 1) >> c.bits;
    }
    all[count++] = c;
  }
  if (r == AN_WP_GOOD) r = an_wp_dots(&f, now, h, true, out, &room);
  while (count--) {
    an_wp_change c = all[count];
    int64_t total = (int64_t)c.w * h;
    if (r != AN_WP_GOOD) { if (c.kind != 2) free(c.data); continue; }
    if (c.kind == 2) for (int64_t i = 0; i < total; i++) { uint32_t g = out[i] >> 8 & 255; out[i] = an_wp_add(out[i], g << 16 | g); }
    int tiles = (c.w + (1 << c.bits) - 1) >> c.bits;
    if (c.kind == 1) for (int y = 0; y < h; y++) for (int x = 0; x < c.w; x++) {
      uint32_t m = c.data[(y >> c.bits) * tiles + (x >> c.bits)], *d = &out[(int64_t)y * c.w + x];
      int green = (int8_t)(*d >> 8), red = *d >> 16 & 255, blue = *d & 255;
      red = (red + (((int8_t)m * green) >> 5)) & 255;
      blue = (blue + (((int8_t)(m >> 8) * green) >> 5) + (((int8_t)(m >> 16) * (int8_t)red) >> 5)) & 255;
      *d = (*d & 0xFF00FF00u) | (uint32_t)red << 16 | (uint32_t)blue;
    }
    if (c.kind == 0) for (int y = 0; y < h; y++) {
      uint32_t *d = out + (int64_t)y * c.w;
      for (int x = 0; x < c.w; x++) {
        int how = c.data[(y >> c.bits) * tiles + (x >> c.bits)] >> 8 & 15;
        d[x] = an_wp_add(d[x], !y ? (x ? d[x - 1] : 0xFF000000u) : !x ? d[x - c.w] : an_wp_guess(how, d[x - 1], d[x - c.w], d[x - c.w + 1], d[x - c.w - 1]));
      }
    }
    if (c.kind == 3) { // more dots come out than are in, so from the end to the start
      int in_w = (c.w + (1 << c.bits) - 1) >> c.bits, each = 8 >> c.bits;
      for (int y = h; y--;) for (int x = c.w; x--;) {
        uint32_t g = out[(int64_t)y * in_w + (x >> c.bits)] >> 8 & 255;
        out[(int64_t)y * c.w + x] = c.data[g >> (each * (x & ((1 << c.bits) - 1))) & ((1u << each) - 1)];
      }
    }
    if (c.kind != 2) free(c.data);
  }
  return r;
}

static an_wp_result an_wp_size_exact(const uint8_t *p, int64_t len, uint32_t *w, uint32_t *h) {
  if (len < 6 || p[0] != 0x2F || p[4] >> 5) return AN_WP_BROKEN;
  uint32_t v = (uint32_t)p[1] | (uint32_t)p[2] << 8 | (uint32_t)p[3] << 16 | (uint32_t)p[4] << 24;
  *w = (v & 0x3FFF) + 1, *h = (v >> 14 & 0x3FFF) + 1;
  return AN_WP_GOOD;
}

// ---------- The transparency beside a picture with a loss ----------

static an_wp_result an_wp_read_clear(const uint8_t *p, int64_t len, int w, int h, uint32_t *out) { // changes only the highest byte
  int64_t total = (int64_t)w * h;
  if (len < 2 || (p[0] & 3) > 1) return AN_WP_BROKEN;
  int filter = p[0] >> 2 & 3;
  uint8_t *a = malloc((size_t)total);
  if (!a) return AN_WP_MEMORY;
  if (p[0] & 1) {
    uint32_t *dots = malloc((size_t)total * 4);
    an_wp_result r = dots ? an_wp_read_exact(p + 1, len - 1, w, h, dots) : AN_WP_MEMORY;
    for (int64_t i = 0; r == AN_WP_GOOD && i < total; i++) a[i] = (uint8_t)(dots[i] >> 8);
    free(dots);
    if (r != AN_WP_GOOD) return free(a), r;
  } else {
    if (len - 1 < total) return free(a), AN_WP_BROKEN;
    memcpy(a, p + 1, (size_t)total);
  }
  for (int y = 0; y < h; y++) {
    uint8_t *d = a + (int64_t)y * w;
    for (int x = 0; filter && x < w; x++) {
      int guess = !y ? (x ? d[x - 1] : 0) : filter == 2 || !x ? d[x - w] : filter == 1 ? d[x - 1] : an_wp_byte(d[x - 1] + d[x - w] - d[x - w - 1]);
      if (filter == 1 && !x && y) guess = d[-w];
      d[x] = (uint8_t)(d[x] + guess);
    }
  }
  for (int64_t i = 0; i < total; i++) out[i] = (out[i] & 0xFFFFFFu) | (uint32_t)a[i] << 24;
  free(a);
  return AN_WP_GOOD;
}

// ---------- The file ----------

typedef struct {
  const uint8_t *picture, *clear;
  int64_t picture_len, clear_len;
  uint32_t w, h;
  bool exact;
  int turn; // how the camera was held, 1 to 8
} an_webp;

static uint32_t an_wp_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int an_wp_turn(const uint8_t *p, int64_t len) { // from the EXIF part
  if (len >= 6 && !memcmp(p, "Exif\0", 6)) p += 6, len -= 6;
  if (len < 14 || (p[0] != 'I' && p[0] != 'M')) return 1;
  bool big = p[0] == 'M';
#define U16(at) (uint32_t)(big ? p[at] << 8 | p[(at) + 1] : p[at] | p[(at) + 1] << 8)
  int64_t at = big ? (int64_t)U16(4) << 16 | U16(6) : (int64_t)an_wp_u32(p + 4);
  if (at > len - 2) return 1;
  int count = (int)U16(at);
  for (at += 2; count-- && at + 12 <= len; at += 12) if (U16(at) == 0x112) { int v = (int)U16(at + 8); return v >= 1 && v <= 8 ? v : 1; }
#undef U16
  return 1;
}

static bool an_webp_is(const uint8_t *p, int64_t len) { return len >= 12 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4); }

static an_wp_result an_webp_look(const uint8_t *p, int64_t len, an_webp *out) { // of a moving picture: the first one
  *out = (an_webp){.turn = 1};
  if (!an_webp_is(p, len)) return AN_WP_OTHER;
  int64_t end = 8 + (int64_t)an_wp_u32(p + 4);
  if (end > len) return AN_WP_BROKEN; // cut off
  bool moving = false;
  for (int64_t at = 12; end - at >= 8;) {
    const uint8_t *data = p + at + 8;
    int64_t size = an_wp_u32(p + at + 4), next = at + 8 + size + (size & 1);
    if (size > end - at - 8) return AN_WP_BROKEN;
    if (!memcmp(p + at, "ANMF", 4) && !out->picture && !moving) {
      if (size < 16) return AN_WP_BROKEN;
      moving = true, at += 24; // its parts are inside
      continue;
    }
    if (!memcmp(p + at, "ALPH", 4) && !out->picture) out->clear = data, out->clear_len = size;
    if (!out->picture && (!memcmp(p + at, "VP8 ", 4) || !memcmp(p + at, "VP8L", 4))) {
      out->picture = data, out->picture_len = size, out->exact = p[at + 3] == 'L';
      an_wp_result r = out->exact ? an_wp_size_exact(data, size, &out->w, &out->h) : an_wp_size_loss(data, size, &out->w, &out->h);
      if (r != AN_WP_GOOD) return r;
    }
    if (!memcmp(p + at, "EXIF", 4)) out->turn = an_wp_turn(data, size);
    at = next;
  }
  return out->picture ? AN_WP_GOOD : AN_WP_BROKEN;
}

// Each dot is blue, green, red and how much it covers, from the lowest byte on. `out` has room for w x h.
static an_wp_result an_webp_read(const an_webp *a, uint32_t *out) {
  if (a->exact) {
    an_wp_result r = an_wp_read_exact(a->picture + 5, a->picture_len - 5, (int)a->w, (int)a->h, out);
    if (r == AN_WP_GOOD && !(a->picture[4] >> 4 & 1)) for (int64_t i = 0; i < (int64_t)a->w * a->h; i++) out[i] |= 0xFF000000u;
    return r;
  }
  an_wp_result r = an_wp_read_loss(a->picture, a->picture_len, a->w, a->h, out);
  return r == AN_WP_GOOD && a->clear ? an_wp_read_clear(a->clear, a->clear_len, (int)a->w, (int)a->h, out) : r;
}

#undef AVG2
#undef AVG3
#pragma GCC diagnostic pop
#endif

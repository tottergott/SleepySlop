/* Small procedural sprite for the rain cloud effect around the face, drawn once into an ARGB8888 buffer. Pure C. */
#pragma once
#include <stdint.h>

void doodle_rain_cloud(uint32_t *px, int w, int h); /* dark rain cloud, about 170x80 */

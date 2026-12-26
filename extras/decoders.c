// Only the digest-checked, embedded GLB and its PNG are decoded.
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

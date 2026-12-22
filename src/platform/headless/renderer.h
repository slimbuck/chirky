#ifndef CHIRKY_HEADLESS_RENDERER_H
#define CHIRKY_HEADLESS_RENDERER_H
/* Framebuffer access for the software rect_renderer.h implementation. */
void headless_clear(unsigned char red,unsigned char green,unsigned char blue);
/* Copies the whole framebuffer as top-down RGB8, width*height*3 bytes. */
void headless_read(unsigned char *rgb);
#endif

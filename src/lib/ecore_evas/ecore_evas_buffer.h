#ifndef _ECORE_EVAS_BUFFER_PRIVATE_H_
#define _ECORE_EVAS_BUFFER_PRIVATE_H_

typedef struct _Ecore_Evas_Engine_Buffer_Data Ecore_Evas_Engine_Buffer_Data;

struct _Ecore_Evas_Engine_Buffer_Data {
   void *pixels;
   Evas_Object *image;
   void  (*free_func) (void *data, void *pix);
   void *(*alloc_func) (void *data, int size);
   void *data;
   Eina_Bool lock_data : 1;
   Eina_Bool resized : 1;
   /* Between the RENDER_PRE and the RENDER_POST of the canvas */
   Eina_Bool rendering : 1;
   /* The canvas, to take its callbacks off, while it is not freed */
   Evas *evas;
   Eina_Bool evas_alive : 1;
};

#endif /* _ECORE_EVAS_BUFFER_PRIVATE_H_ */

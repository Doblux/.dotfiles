/* See LICENSE file for copyright and license details. */

typedef struct {
	Cursor cursor;
} Cur;

typedef struct {
	unsigned long pixel;
} Clr;

typedef struct {
	Display *dpy;
	int screen;
} Drw;

/* Drawable abstraction */
Drw *drw_create(Display *dpy, int screen);
void drw_free(Drw *drw);

/* Colorscheme abstraction */
Clr *drw_scm_create(Drw *drw, const char *clrnames[], size_t clrcount);
void drw_scm_free(Clr *scm);

/* Cursor abstraction */
Cur *drw_cur_create(Drw *drw, int shape);
void drw_cur_free(Drw *drw, Cur *cursor);

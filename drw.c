/* See LICENSE file for copyright and license details. */
#include <stdlib.h>
#include <X11/Xlib.h>

#include "drw.h"
#include "util.h"

Drw *
drw_create(Display *dpy, int screen)
{
	Drw *drw = ecalloc(1, sizeof(Drw));

	drw->dpy = dpy;
	drw->screen = screen;

	return drw;
}

void
drw_free(Drw *drw)
{
	free(drw);
}

static void
drw_clr_create(Drw *drw, Clr *dest, const char *clrname)
{
	XColor sdef, edef;

	if (!XAllocNamedColor(drw->dpy, DefaultColormap(drw->dpy, drw->screen),
	                      clrname, &sdef, &edef))
		die("error, cannot allocate color '%s'", clrname);
	dest->pixel = sdef.pixel;
}

Clr *
drw_scm_create(Drw *drw, const char *clrnames[], size_t clrcount)
{
	size_t i;
	Clr *ret;

	if (!drw || !clrnames || clrcount < 1 || !(ret = ecalloc(clrcount, sizeof(Clr))))
		return NULL;

	for (i = 0; i < clrcount; i++)
		drw_clr_create(drw, &ret[i], clrnames[i]);
	return ret;
}

void
drw_scm_free(Clr *scm)
{
	free(scm);
}

Cur *
drw_cur_create(Drw *drw, int shape)
{
	Cur *cur;

	if (!drw || !(cur = ecalloc(1, sizeof(Cur))))
		return NULL;

	cur->cursor = XCreateFontCursor(drw->dpy, shape);

	return cur;
}

void
drw_cur_free(Drw *drw, Cur *cursor)
{
	if (!cursor)
		return;

	XFreeCursor(drw->dpy, cursor->cursor);
	free(cursor);
}

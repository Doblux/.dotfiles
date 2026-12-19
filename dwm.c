/* See LICENSE file for copyright and license details.
 *
 * dynamic window manager is designed like any other X client as well. It is
 * driven through handling X events. In contrast to other X clients, a window
 * manager selects for SubstructureRedirectMask on the root window, to receive
 * events about window (dis-)appearance. Only one X connection at a time is
 * allowed to select for this event mask.
 *
 * The event handlers of dwm are organized in an array which is accessed
 * whenever a new event has been fetched. This allows event dispatching
 * in O(1) time.
 *
 * Each child of the root window is called a client, except windows which have
 * set the override_redirect flag. Clients are organized in a linked client
 * list on each monitor, the focus history is remembered through a stack list
 * on each monitor. Each client contains a bit array to indicate the tags of a
 * client.
 *
 * Keys and tagging rules are organized as arrays and defined in config.h.
 *
 * To understand everything else, start reading main().
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#ifdef XINERAMA
#include <X11/extensions/Xinerama.h>
#endif /* XINERAMA */

#include "drw.h"
#include "tomlparser.h"
#include "util.h"

/* macros */
#define BUTTONMASK              (ButtonPressMask|ButtonReleaseMask)
#define CLEANMASK(mask)         (mask & ~(numlockmask|LockMask) & (ShiftMask|ControlMask|Mod1Mask|Mod2Mask|Mod3Mask|Mod4Mask|Mod5Mask))
#define INTERSECT(x,y,w,h,m)    (MAX(0, MIN((x)+(w),(m)->wx+(m)->ww) - MAX((x),(m)->wx)) \
                               * MAX(0, MIN((y)+(h),(m)->wy+(m)->wh) - MAX((y),(m)->wy)))
#define ISVISIBLE(C)            ((C->tags & C->mon->tagset[C->mon->seltags]))
#define MOUSEMASK               (BUTTONMASK|PointerMotionMask)
#define MFACTSTEP               0.05f
#define VFACTMIN                0.1f
#define VFACTSTEP               0.1f
#define WIDTH(X)                ((X)->w + 2 * (X)->bw)
#define HEIGHT(X)               ((X)->h + 2 * (X)->bw)
#define TAGMASK                 ((1 << LENGTH(tags)) - 1)

/* enums */
enum { CurNormal, CurResize, CurMove, CurLast }; /* cursor */
enum { SchemeNorm, SchemeSel }; /* color schemes */
enum { ColBorder }; /* color index */
enum { NetSupported, NetWMName, NetWMState, NetWMCheck,
       NetWMFullscreen, NetActiveWindow, NetWMWindowType,
       NetWMWindowTypeDialog, NetWMWindowTypeDock, NetClientList, NetLast }; /* EWMH atoms */
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMLast }; /* default atoms */
enum { ClkClientWin, ClkRootWin, ClkLast }; /* clicks */

typedef union {
	int i;
	unsigned int ui;
	const void *v;
} Arg;

typedef struct {
	unsigned int click;
	unsigned int mask;
	unsigned int button;
	void (*func)(const Arg *arg);
	const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct Client Client;
struct Client {
	char name[256];
	float mina, maxa;
	float vfact; /* relative height weight in tile() */
	int x, y, w, h;
	int oldx, oldy, oldw, oldh;
	int basew, baseh, incw, inch, maxw, maxh, minw, minh, hintsvalid;
	int bw, oldbw;
	unsigned int tags;
	int isfixed, isfloating, isurgent, neverfocus, oldstate, isfullscreen;
	int mousefloat; /* floated with the mouse; undone by setlayout */
	Client *next;
	Client *snext;
	Monitor *mon;
	Window win;
};

typedef struct {
	unsigned int mod;
	KeySym keysym;
	void (*func)(const Arg *);
	Arg arg;
} Key;

typedef struct {
	void (*arrange)(Monitor *);
} Layout;

struct Monitor {
	float mfact;
	int nmaster;
	int num;
	int mx, my, mw, mh;   /* screen size */
	int wx, wy, ww, wh;   /* window area  */
	unsigned int seltags;
	unsigned int sellt;
	unsigned int tagset[2];
	Client *clients;
	Client *sel;
	Client *stack;
	Monitor *next;
	const Layout *lt[2];
};

typedef struct {
	const char *class;
	const char *instance;
	const char *title;
	unsigned int tags;
	int isfloating;
	int monitor;
} Rule;

/* function declarations */
static void applyrules(Client *c);
static int applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact);
static void arrange(Monitor *m);
static void arrangemon(Monitor *m);
static void attach(Client *c);
static void attachstack(Client *c);
static void bstack(Monitor *m);
static void buttonpress(XEvent *e);
static void checkotherwm(void);
static void cleanup(void);
static void cleanupmon(Monitor *mon);
static void clientmessage(XEvent *e);
static void configure(Client *c);
static void configurenotify(XEvent *e);
static void configurerequest(XEvent *e);
static Monitor *createmon(void);
static void cyclelayout(const Arg *arg);
static void destroynotify(XEvent *e);
static void detach(Client *c);
static void detachstack(Client *c);
static Client *dirtarget(Client *c, int dir);
static Monitor *dirtomon(int dir);
static void enternotify(XEvent *e);
static void focus(Client *c);
static void focusdir(const Arg *arg);
static void focusin(XEvent *e);
static void focusmon(const Arg *arg);
static void focusstack(const Arg *arg);
static Atom getatomprop(Client *c, Atom prop);
static int getrootptr(int *x, int *y);
static long getstate(Window w);
static int gettextprop(Window w, Atom atom, char *text, unsigned int size);
static void gaplessgrid(Monitor *m);
static void grabbuttons(Client *c, int focused);
static void grabkeys(void);
static void incnmaster(const Arg *arg);
static void ipcaccept(void);
static void ipccleanup(void);
static void ipccommand(char *line);
static void ipcread(int slot);
static void ipcsetup(void);
static void keypress(XEvent *e);
static void killclient(const Arg *arg);
static void loadconfig(void);
static void manage(Window w, XWindowAttributes *wa);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void motionnotify(XEvent *e);
static void movemouse(const Arg *arg);
static Client *nexttiled(Client *c);
static void pop(Client *c);
static void propertynotify(XEvent *e);
static void publishstate(void);
static void quit(const Arg *arg);
static Monitor *recttomon(int x, int y, int w, int h);
static void resize(Client *c, int x, int y, int w, int h, int interact);
static void resizeclient(Client *c, int x, int y, int w, int h);
static void resizemouse(const Arg *arg);
static void resizestep(const Arg *arg);
static void restack(Monitor *m);
static void run(void);
static void runautostart(void);
static void scan(void);
static int sendevent(Client *c, Atom proto);
static void sendmon(Client *c, Monitor *m);
static void setclientstate(Client *c, long state);
static void setfocus(Client *c);
static void setfullscreen(Client *c, int fullscreen);
static void setlayout(const Arg *arg);
static void setup(void);
static void seturgent(Client *c, int urg);
static void showhide(Client *c);
static void sighup(int unused);
static void sigterm(int unused);
static void spawn(const Arg *arg);
static void swapdir(const Arg *arg);
static void tag(const Arg *arg);
static void tagmon(const Arg *arg);
static void tile(Monitor *m);
static void togglefloating(const Arg *arg);
static void togglefullscreen(const Arg *arg);
static void toggletag(const Arg *arg);
static void toggleview(const Arg *arg);
static void unfocus(Client *c, int setfocus);
static void unmanage(Client *c, int destroyed);
static void unmapnotify(XEvent *e);
static void updatebarpos(Monitor *m);
static void updateclientlist(void);
static int updategeom(void);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void updatetitle(Client *c);
static void updatewindowtype(Client *c);
static void updatewmhints(Client *c);
static void view(const Arg *arg);
static Client *wintoclient(Window w);
static Monitor *wintomon(Window w);
static int xerror(Display *dpy, XErrorEvent *ee);
static int xerrordummy(Display *dpy, XErrorEvent *ee);
static int xerrorstart(Display *dpy, XErrorEvent *ee);
static void zoom(const Arg *arg);

/* variables */
static const char broken[] = "broken";
static int screen;
static int sw, sh;           /* X display screen geometry width, height */
static int (*xerrorxlib)(Display *, XErrorEvent *);
static unsigned int numlockmask = 0;
static void (*handler[LASTEvent]) (XEvent *) = {
	[ButtonPress] = buttonpress,
	[ClientMessage] = clientmessage,
	[ConfigureRequest] = configurerequest,
	[ConfigureNotify] = configurenotify,
	[DestroyNotify] = destroynotify,
	[EnterNotify] = enternotify,
	[FocusIn] = focusin,
	[KeyPress] = keypress,
	[MappingNotify] = mappingnotify,
	[MapRequest] = maprequest,
	[MotionNotify] = motionnotify,
	[PropertyNotify] = propertynotify,
	[UnmapNotify] = unmapnotify
};
static Atom wmatom[WMLast], netatom[NetLast];
static int sigpipe[2] = { -1, -1 };
static volatile sig_atomic_t sigwrite = -1;
/* bar commands: one "view <1-9>" line per command on $XDG_RUNTIME_DIR/dwm.sock */
#define IPC_CLIENTS 4
#define IPC_BUFSIZE 64
static int ipcfd = -1;
static int ipcclient[IPC_CLIENTS] = { -1, -1, -1, -1 };
static char ipcbuf[IPC_CLIENTS][IPC_BUFSIZE];
static size_t ipclen[IPC_CLIENTS];
static char ipcpath[PATH_MAX];
static volatile sig_atomic_t restart = 0;
static volatile sig_atomic_t running = 1;
static Cur *cursor[CurLast];
static Clr **scheme;
static Display *dpy;
static Drw *drw;
static Monitor *mons, *selmon;
static Window root, wmcheckwin, dockwin;

/* configuration, allows nested code to access above variables */
#include "config.h"

/* compile-time check if all tags fit into an unsigned int bit array. */
struct NumTags { char limitexceeded[LENGTH(tags) > 31 ? -1 : 1]; };

/* runtime configuration, replaced by TOML values when available */
static Key *keys = (Key *)defaultkeys;
static size_t nkeys = LENGTH(defaultkeys);
static Rule *rules = (Rule *)defaultrules;
static size_t nrules = LENGTH(defaultrules);

/* compile-time check that layoutnames[] matches layouts[] */
struct NumLayouts { char mismatch[LENGTH(layoutnames) == LENGTH(layouts) ? 1 : -1]; };

/* TOML configuration loading */

typedef struct {
	const char *name;
	void (*func)(const Arg *);
} Action;

static const Action actions[] = {
	{ "cyclelayout",    cyclelayout },
	{ "focusdir",       focusdir },
	{ "focusmon",       focusmon },
	{ "focusstack",     focusstack },
	{ "incnmaster",     incnmaster },
	{ "killclient",     killclient },
	{ "quit",           quit },
	{ "resizestep",     resizestep },
	{ "setlayout",      setlayout },
	{ "spawn",          spawn },
	{ "swapdir",        swapdir },
	{ "tag",            tag },
	{ "tagmon",         tagmon },
	{ "togglefullscreen", togglefullscreen },
	{ "toggletag",      toggletag },
	{ "toggleview",     toggleview },
	{ "view",           view },
	{ "zoom",           zoom },
};

static int
configpath(char *buf, size_t size, const char *name)
{
	const char *home = getenv("HOME");
	int n;

	if (!home)
		return 0;
	n = snprintf(buf, size, "%s%s/%s", home, configdir, name);
	return n > 0 && (size_t)n < size;
}

static char *
estrdup(const char *s)
{
	char *p;

	if (!(p = strdup(s)))
		die("strdup:");
	return p;
}

static int
parsemod(const char *name, unsigned int *mod)
{
	if (!strcmp(name, "Shift"))
		*mod = ShiftMask;
	else if (!strcmp(name, "Control"))
		*mod = ControlMask;
	else if (!strcmp(name, "Mod1"))
		*mod = Mod1Mask;
	else if (!strcmp(name, "Mod2"))
		*mod = Mod2Mask;
	else if (!strcmp(name, "Mod3"))
		*mod = Mod3Mask;
	else if (!strcmp(name, "Mod4"))
		*mod = Mod4Mask;
	else if (!strcmp(name, "Mod5"))
		*mod = Mod5Mask;
	else
		return 0;
	return 1;
}

/* shortcut: commands split on whitespace only, no quoting; upgrade if a
 * command needs an argument containing spaces. */
#define MAXCMD 16
static const char **
splitcmd(const char *s)
{
	char *copy, *tok;
	const char **argv;
	int n = 0;

	copy = estrdup(s);
	argv = ecalloc(MAXCMD + 1, sizeof(char *));
	for (tok = strtok(copy, " \t"); tok; tok = strtok(NULL, " \t")) {
		if (n == MAXCMD) {
			fprintf(stderr, "dwm: command has too many words: '%s'\n", s);
			while (n > 0)
				free((char *)argv[--n]);
			free(copy);
			free(argv);
			return NULL;
		}
		argv[n++] = estrdup(tok);
	}
	free(copy);
	if (n == 0) {
		fprintf(stderr, "dwm: empty command\n");
		free(argv);
		return NULL;
	}
	return argv;
}

static void
warnunknown(const TomlDoc *doc, const char *section, int idx,
            const char *const fields[], size_t nfields, const char *path)
{
	int i;
	size_t j;

	for (i = 0; i < doc->n; i++) {
		const TomlEntry *e = &doc->entries[i];

		if (e->table_idx != idx || strcmp(e->section, section))
			continue;
		for (j = 0; j < nfields; j++)
			if (!strcmp(e->key, fields[j]))
				break;
		if (j == nfields) {
			if (idx < 0)
				fprintf(stderr, "dwm: %s: %s.%s: unknown key, ignoring\n",
				        path, section, e->key);
			else
				fprintf(stderr, "dwm: %s: %s[%d].%s: unknown key, ignoring\n",
				        path, section, idx, e->key);
		}
	}
}

static void
warnunknownsections(const TomlDoc *doc, const char *const sections[],
                    size_t nsections, const char *path)
{
	int i, j;
	size_t k;

	for (i = 0; i < doc->n; i++) {
		for (k = 0; k < nsections; k++)
			if (!strcmp(doc->entries[i].section, sections[k]))
				break;
		if (k < nsections)
			continue;
		for (j = 0; j < i; j++)
			if (!strcmp(doc->entries[j].section, doc->entries[i].section))
				break;
		if (j == i)
			fprintf(stderr, "dwm: %s: unknown section '%s', ignoring\n",
			        path, doc->entries[i].section);
	}
}

static char *
rulestr(const TomlDoc *doc, int idx, const char *key, const char *path)
{
	const TomlValue *v = toml_table_get(doc, "rules", idx, key);

	if (!v)
		return NULL;
	if (v->type != TOML_STRING) {
		fprintf(stderr, "dwm: %s: rules[%d].%s: expected a string\n",
		        path, idx, key);
		return NULL;
	}
	if (v->s[0] == '\0') {
		fprintf(stderr, "dwm: %s: rules[%d].%s: empty string, ignoring\n",
		        path, idx, key);
		return NULL;
	}
	return estrdup(v->s);
}

static void
freerule(Rule *r)
{
	free((char *)r->class);
	free((char *)r->instance);
	free((char *)r->title);
	memset(r, 0, sizeof(*r));
}

static int
parsetag(const TomlValue *v, unsigned int *ui, const char *path, int idx)
{
	if (v->type != TOML_INT) {
		fprintf(stderr, "dwm: %s: keys[%d]: 'tag' must be an integer\n",
		        path, idx);
		return 0;
	}
	if (v->i == -1)
		*ui = ~0u;
	else if (v->i == 0)
		*ui = 0;
	else if (v->i >= 1 && v->i <= (long)LENGTH(tags))
		*ui = 1u << (v->i - 1);
	else {
		fprintf(stderr, "dwm: %s: keys[%d]: tag must be -1 or 1..%zu\n",
		        path, idx, LENGTH(tags));
		return 0;
	}
	return 1;
}

static int
parsekey(const TomlDoc *doc, int idx, Key *k, const char *path)
{
	const TomlValue *v, *mods;
	const char *action;
	unsigned int mod = 0, m;
	KeySym sym;
	size_t i;

	memset(k, 0, sizeof(*k));

	if (!(v = toml_table_get(doc, "keys", idx, "key"))
	|| v->type != TOML_STRING) {
		fprintf(stderr, "dwm: %s: keys[%d]: missing or invalid 'key'\n", path, idx);
		return 0;
	}
	if ((sym = XStringToKeysym(v->s)) == NoSymbol) {
		fprintf(stderr, "dwm: %s: keys[%d]: unknown key '%s'\n", path, idx, v->s);
		return 0;
	}

	if (!(mods = toml_table_get(doc, "keys", idx, "mods"))
	|| mods->type != TOML_ARRAY || mods->a.len == 0) {
		fprintf(stderr, "dwm: %s: keys[%d]: missing or invalid 'mods' array\n",
		        path, idx);
		return 0;
	}
	for (i = 0; i < (size_t)mods->a.len; i++) {
		if (!parsemod(mods->a.items[i], &m)) {
			fprintf(stderr, "dwm: %s: keys[%d]: unknown modifier '%s'\n",
			        path, idx, mods->a.items[i]);
			return 0;
		}
		mod |= m;
	}

	if (!(v = toml_table_get(doc, "keys", idx, "action"))
	|| v->type != TOML_STRING) {
		fprintf(stderr, "dwm: %s: keys[%d]: missing or invalid 'action'\n",
		        path, idx);
		return 0;
	}
	action = v->s;
	for (i = 0; i < LENGTH(actions); i++)
		if (!strcmp(action, actions[i].name))
			break;
	if (i == LENGTH(actions)) {
		fprintf(stderr, "dwm: %s: keys[%d]: unknown action '%s'\n",
		        path, idx, action);
		return 0;
	}

	k->mod = mod;
	k->keysym = sym;
	k->func = actions[i].func;

	if (k->func == spawn) {
		if (!(v = toml_table_get(doc, "keys", idx, "command"))
		|| v->type != TOML_STRING) {
			fprintf(stderr, "dwm: %s: keys[%d]: spawn needs a 'command' string\n",
			        path, idx);
			return 0;
		}
		if (!(k->arg.v = splitcmd(v->s)))
			return 0;
	} else if (k->func == setlayout) {
		if (!(v = toml_table_get(doc, "keys", idx, "layout"))
		|| v->type != TOML_STRING) {
			fprintf(stderr, "dwm: %s: keys[%d]: setlayout needs a 'layout' string\n",
			        path, idx);
			return 0;
		}
		for (i = 0; i < LENGTH(layoutnames); i++)
			if (!strcmp(v->s, layoutnames[i]))
				break;
		if (i == LENGTH(layoutnames)) {
			fprintf(stderr, "dwm: %s: keys[%d]: unknown layout '%s'\n",
			        path, idx, v->s);
			return 0;
		}
		k->arg.v = &layouts[i];
	} else if (k->func == cyclelayout) {
		if ((v = toml_table_get(doc, "keys", idx, "arg_i"))) {
			if (v->type != TOML_INT) {
				fprintf(stderr, "dwm: %s: keys[%d]: cyclelayout 'arg_i' must be an integer\n",
				        path, idx);
				return 0;
			}
			k->arg.i = (int)v->i;
		}
	} else if (k->func == view) {
		if ((v = toml_table_get(doc, "keys", idx, "tag"))
		&& !parsetag(v, &k->arg.ui, path, idx))
			return 0;
	} else if (k->func == toggleview || k->func == tag
	        || k->func == toggletag) {
		if (!(v = toml_table_get(doc, "keys", idx, "tag"))) {
			fprintf(stderr, "dwm: %s: keys[%d]: action needs a 'tag' integer\n",
			        path, idx);
			return 0;
		}
		if (!parsetag(v, &k->arg.ui, path, idx))
			return 0;
		if (k->arg.ui == 0) {
			fprintf(stderr, "dwm: %s: keys[%d]: tag must be -1 or 1..%zu\n",
			        path, idx, LENGTH(tags));
			return 0;
		}
	} else if (k->func == focusdir || k->func == focusstack
	        || k->func == incnmaster || k->func == focusmon
	        || k->func == tagmon || k->func == resizestep
	        || k->func == swapdir || k->func == quit) {
		if (!(v = toml_table_get(doc, "keys", idx, "arg_i"))
		|| v->type != TOML_INT) {
			fprintf(stderr, "dwm: %s: keys[%d]: action needs an integer 'arg_i'\n",
			        path, idx);
			return 0;
		}
		k->arg.i = (int)v->i;
	}
	return 1;
}

static void
loadhotkeys(void)
{
	static const char *const fields[] = {
		"mods", "key", "action", "command", "tag", "arg_i", "layout"
	};
	static const char *const sections[] = { "keys" };
	char path[PATH_MAX];
	TomlDoc *doc;
	Key *newkeys;
	int n, i, nvalid = 0;

	if (!configpath(path, sizeof(path), "hotkeys.toml")) {
		fprintf(stderr, "dwm: cannot build hotkeys.toml path, using built-in keybindings\n");
		return;
	}
	doc = ecalloc(1, sizeof(TomlDoc));
	if (!toml_parse(path, doc)) {
		fprintf(stderr, "dwm: %s: cannot open, using built-in keybindings\n", path);
		free(doc);
		return;
	}
	warnunknownsections(doc, sections, LENGTH(sections), path);
	if ((n = toml_table_count(doc, "keys")) == 0) {
		fprintf(stderr, "dwm: %s: no [[keys]] entries, using built-in keybindings\n", path);
		free(doc);
		return;
	}
	newkeys = ecalloc((size_t)n, sizeof(Key));
	for (i = 0; i < n; i++) {
		warnunknown(doc, "keys", i, fields, LENGTH(fields), path);
		if (parsekey(doc, i, &newkeys[nvalid], path))
			nvalid++;
	}
	if (nvalid == 0) {
		fprintf(stderr, "dwm: %s: no valid keys, using built-in keybindings\n", path);
		free(newkeys);
		free(doc);
		return;
	}
	keys = newkeys;
	nkeys = (size_t)nvalid;
	fprintf(stderr, "dwm: %s: loaded %d keybindings\n", path, nvalid);
	free(doc);
}

static int
parserule(const TomlDoc *doc, int idx, Rule *r, const char *path)
{
	const TomlValue *v;
	int i;

	memset(r, 0, sizeof(*r));
	r->monitor = -1;

	r->class = rulestr(doc, idx, "class", path);
	r->instance = rulestr(doc, idx, "instance", path);
	r->title = rulestr(doc, idx, "title", path);
	if (!r->class && !r->instance && !r->title) {
		fprintf(stderr, "dwm: %s: rules[%d]: needs class, instance or title\n",
		        path, idx);
		goto fail;
	}

	if ((v = toml_table_get(doc, "rules", idx, "tags"))) {
		if (v->type != TOML_ARRAY || v->a.len == 0) {
			fprintf(stderr, "dwm: %s: rules[%d]: 'tags' must be a non-empty array of strings\n",
			        path, idx);
			goto fail;
		}
		for (i = 0; i < v->a.len; i++) {
			char *end;
			long t = strtol(v->a.items[i], &end, 10);

			if (*end || t < 1 || t > (long)LENGTH(tags)) {
				fprintf(stderr, "dwm: %s: rules[%d]: unknown tag '%s'\n",
				        path, idx, v->a.items[i]);
				continue;
			}
			r->tags |= 1u << (t - 1);
		}
	}

	if ((v = toml_table_get(doc, "rules", idx, "floating"))) {
		if (v->type != TOML_INT) {
			fprintf(stderr, "dwm: %s: rules[%d]: 'floating' must be 0 or 1\n",
			        path, idx);
			goto fail;
		}
		r->isfloating = v->i != 0;
	}

	if ((v = toml_table_get(doc, "rules", idx, "monitor"))) {
		if (v->type != TOML_INT) {
			fprintf(stderr, "dwm: %s: rules[%d]: 'monitor' must be an integer\n",
			        path, idx);
			goto fail;
		}
		r->monitor = (int)v->i;
	}
	return 1;
fail:
	freerule(r);
	return 0;
}

static void
loadrules(void)
{
	static const char *const fields[] = {
		"class", "instance", "title", "tags", "floating", "monitor"
	};
	static const char *const sections[] = { "rules" };
	char path[PATH_MAX];
	TomlDoc *doc;
	Rule *newrules;
	int n, i, nvalid = 0;

	if (!configpath(path, sizeof(path), "window-rules.toml")) {
		fprintf(stderr, "dwm: cannot build window-rules.toml path, using built-in rules\n");
		return;
	}
	doc = ecalloc(1, sizeof(TomlDoc));
	if (!toml_parse(path, doc)) {
		fprintf(stderr, "dwm: %s: cannot open, using built-in rules\n", path);
		free(doc);
		return;
	}
	warnunknownsections(doc, sections, LENGTH(sections), path);
	if ((n = toml_table_count(doc, "rules")) == 0) {
		fprintf(stderr, "dwm: %s: no [[rules]] entries, using built-in rules\n", path);
		free(doc);
		return;
	}
	newrules = ecalloc((size_t)n, sizeof(Rule));
	for (i = 0; i < n; i++) {
		warnunknown(doc, "rules", i, fields, LENGTH(fields), path);
		if (parserule(doc, i, &newrules[nvalid], path))
			nvalid++;
	}
	if (nvalid == 0) {
		fprintf(stderr, "dwm: %s: no valid rules, using built-in rules\n", path);
		free(newrules);
		free(doc);
		return;
	}
	rules = newrules;
	nrules = (size_t)nvalid;
	fprintf(stderr, "dwm: %s: loaded %d window rules\n", path, nvalid);
	free(doc);
}

static int
validcolor(const char *name)
{
	XColor sdef, edef;

	return XAllocNamedColor(dpy, DefaultColormap(dpy, screen), name, &sdef, &edef);
}

static void
loadthemestr(const TomlDoc *doc, const char *section, const char *key,
             const char *path, const char **dst, char *buf, size_t bufsz,
             int iscolor, int *applied)
{
	const TomlValue *v;
	size_t len;

	if (!(v = toml_get(doc, section, key)))
		return;
	if (v->type != TOML_STRING || !v->s[0]) {
		fprintf(stderr, "dwm: %s: %s.%s: invalid %s, keeping default\n",
		        path, section, key, iscolor ? "color" : "value");
		return;
	}
	len = strlen(v->s);
	if (len >= bufsz || (iscolor && !validcolor(v->s))) {
		fprintf(stderr, "dwm: %s: %s.%s: invalid %s, keeping default\n",
		        path, section, key, iscolor ? "color" : "value");
		return;
	}
	memcpy(buf, v->s, len + 1);
	*dst = buf;
	(*applied)++;
}

static long
loadthemeint(const TomlDoc *doc, const char *section, const char *key,
             const char *path, long min, long max, long fallback, int *applied)
{
	const TomlValue *v;

	if (!(v = toml_get(doc, section, key)))
		return fallback;
	if (v->type != TOML_INT || v->i < min || v->i > max) {
		fprintf(stderr, "dwm: %s: %s.%s: invalid value, keeping %ld\n",
		        path, section, key, fallback);
		return fallback;
	}
	(*applied)++;
	return v->i;
}

static void
loadtheme(void)
{
	static const char *const themekeys[] = { "borderpx", "snap", "barheight" };
	static const char *const colorkeys[] = {
		"norm", "sel", "background", "divider", "text", "muted",
		"occupied", "accent", "accentText"
	};
	static const char *const fontkeys[] = {
		"fontFamily", "fontFallback", "fontSize", "titleSize"
	};
	static const char *const sections[] = { "theme", "colors", "font" };
	static char normcolor[TOML_MAX_STR], selcolor[TOML_MAX_STR];
	static char background_buf[128], divider_buf[128], text_buf[128];
	static char muted_buf[128], occupied_buf[128], accent_buf[128];
	static char accent_text_buf[128];
	static char font_family_buf[128], font_fallback_buf[128];
	char path[PATH_MAX];
	TomlDoc *doc;
	int applied = 0;

	if (!configpath(path, sizeof(path), "themes.toml")) {
		fprintf(stderr, "dwm: cannot build themes.toml path, using built-in theme\n");
		return;
	}
	doc = ecalloc(1, sizeof(TomlDoc));
	if (!toml_parse(path, doc)) {
		fprintf(stderr, "dwm: %s: cannot open, using built-in theme\n", path);
		free(doc);
		return;
	}
	if (doc->n == 0) {
		fprintf(stderr, "dwm: %s: empty, using built-in theme\n", path);
		free(doc);
		return;
	}
	warnunknownsections(doc, sections, LENGTH(sections), path);
	warnunknown(doc, "theme", -1, themekeys, LENGTH(themekeys), path);
	warnunknown(doc, "colors", -1, colorkeys, LENGTH(colorkeys), path);
	warnunknown(doc, "font", -1, fontkeys, LENGTH(fontkeys), path);

	borderpx = (unsigned int)loadthemeint(doc, "theme", "borderpx", path,
	                                      0, 64, borderpx, &applied);
	snap = (unsigned int)loadthemeint(doc, "theme", "snap", path,
	                                  0, 1000, snap, &applied);
	barheight = (unsigned int)loadthemeint(doc, "theme", "barheight", path,
	                                       0, 1000, barheight, &applied);
	loadthemestr(doc, "colors", "norm", path, &colors[SchemeNorm][0], normcolor,
	             sizeof normcolor, 1, &applied);
	loadthemestr(doc, "colors", "sel", path, &colors[SchemeSel][0], selcolor,
	             sizeof selcolor, 1, &applied);
	loadthemestr(doc, "colors", "background", path, &theme_background, background_buf,
	             sizeof background_buf, 1, &applied);
	loadthemestr(doc, "colors", "divider", path, &theme_divider, divider_buf,
	             sizeof divider_buf, 1, &applied);
	loadthemestr(doc, "colors", "text", path, &theme_text, text_buf,
	             sizeof text_buf, 1, &applied);
	loadthemestr(doc, "colors", "muted", path, &theme_muted, muted_buf,
	             sizeof muted_buf, 1, &applied);
	loadthemestr(doc, "colors", "occupied", path, &theme_occupied, occupied_buf,
	             sizeof occupied_buf, 1, &applied);
	loadthemestr(doc, "colors", "accent", path, &theme_accent, accent_buf,
	             sizeof accent_buf, 1, &applied);
	loadthemestr(doc, "colors", "accentText", path, &theme_accent_text, accent_text_buf,
	             sizeof accent_text_buf, 1, &applied);
	loadthemestr(doc, "font", "fontFamily", path, &theme_font_family, font_family_buf,
	             sizeof font_family_buf, 0, &applied);
	loadthemestr(doc, "font", "fontFallback", path, &theme_font_fallback, font_fallback_buf,
	             sizeof font_fallback_buf, 0, &applied);
	theme_font_size = (int)loadthemeint(doc, "font", "fontSize", path,
	                                    1, 256, theme_font_size, &applied);
	theme_title_size = (int)loadthemeint(doc, "font", "titleSize", path,
	                                     1, 256, theme_title_size, &applied);
	if (applied == 0)
		fprintf(stderr, "dwm: %s: no valid theme entries, using built-in theme\n", path);
	else
		fprintf(stderr, "dwm: %s: loaded theme\n", path);
	free(doc);
}

static void
loadconfig(void)
{
	if (!getenv("HOME")) {
		fprintf(stderr, "dwm: HOME is not set, using built-in configuration\n");
		return;
	}
	loadhotkeys();
	loadrules();
	loadtheme();
}

/* function implementations */
void
applyrules(Client *c)
{
	const char *class, *instance;
	size_t i;
	const Rule *r;
	Monitor *m;
	XClassHint ch = { NULL, NULL };

	/* rule matching */
	c->isfloating = 0;
	c->tags = 0;
	XGetClassHint(dpy, c->win, &ch);
	class    = ch.res_class ? ch.res_class : broken;
	instance = ch.res_name  ? ch.res_name  : broken;

	for (i = 0; i < nrules; i++) {
		r = &rules[i];
		if ((!r->title || strstr(c->name, r->title))
		&& (!r->class || strstr(class, r->class))
		&& (!r->instance || strstr(instance, r->instance)))
		{
			c->isfloating = r->isfloating;
			c->tags |= r->tags;
			for (m = mons; m && m->num != r->monitor; m = m->next);
			if (m)
				c->mon = m;
		}
	}
	if (ch.res_class)
		XFree(ch.res_class);
	if (ch.res_name)
		XFree(ch.res_name);
	c->tags = c->tags & TAGMASK ? c->tags & TAGMASK : c->mon->tagset[c->mon->seltags];
}

int
applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact)
{
	int baseismin;
	Monitor *m = c->mon;

	/* set minimum possible */
	*w = MAX(1, *w);
	*h = MAX(1, *h);
	if (interact) {
		if (*x > sw)
			*x = sw - WIDTH(c);
		if (*y > sh)
			*y = sh - HEIGHT(c);
		if (*x + *w + 2 * c->bw < 0)
			*x = 0;
		if (*y + *h + 2 * c->bw < 0)
			*y = 0;
	} else {
		if (*x >= m->wx + m->ww)
			*x = m->wx + m->ww - WIDTH(c);
		if (*y >= m->wy + m->wh)
			*y = m->wy + m->wh - HEIGHT(c);
		if (*x + *w + 2 * c->bw <= m->wx)
			*x = m->wx;
		if (*y + *h + 2 * c->bw <= m->wy)
			*y = m->wy;
	}
	if (resizehints || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
		if (!c->hintsvalid)
			updatesizehints(c);
		/* see last two sentences in ICCCM 4.1.2.3 */
		baseismin = c->basew == c->minw && c->baseh == c->minh;
		if (!baseismin) { /* temporarily remove base dimensions */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for aspect limits */
		if (c->mina > 0 && c->maxa > 0) {
			if (c->maxa < (float)*w / *h)
				*w = *h * c->maxa + 0.5;
			else if (c->mina < (float)*h / *w)
				*h = *w * c->mina + 0.5;
		}
		if (baseismin) { /* increment calculation requires this */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for increment value */
		if (c->incw)
			*w -= *w % c->incw;
		if (c->inch)
			*h -= *h % c->inch;
		/* restore base dimensions */
		*w = MAX(*w + c->basew, c->minw);
		*h = MAX(*h + c->baseh, c->minh);
		if (c->maxw)
			*w = MIN(*w, c->maxw);
		if (c->maxh)
			*h = MIN(*h, c->maxh);
	}
	return *x != c->x || *y != c->y || *w != c->w || *h != c->h;
}

void
arrange(Monitor *m)
{
	if (m)
		showhide(m->stack);
	else for (m = mons; m; m = m->next)
		showhide(m->stack);
	if (m) {
		arrangemon(m);
		restack(m);
	} else for (m = mons; m; m = m->next)
		arrangemon(m);
	publishstate();
}

void
arrangemon(Monitor *m)
{
	if (m->lt[m->sellt]->arrange)
		m->lt[m->sellt]->arrange(m);
}

void
attach(Client *c)
{
	c->next = c->mon->clients;
	c->mon->clients = c;
}

void
attachstack(Client *c)
{
	c->snext = c->mon->stack;
	c->mon->stack = c;
}

void
buttonpress(XEvent *e)
{
	unsigned int i, click;
	Client *c;
	Monitor *m;
	XButtonPressedEvent *ev = &e->xbutton;

	click = ClkRootWin;
	/* focus monitor if necessary */
	if ((m = wintomon(ev->window)) && m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	if ((c = wintoclient(ev->window))) {
		focus(c);
		restack(selmon);
		XAllowEvents(dpy, ReplayPointer, CurrentTime);
		click = ClkClientWin;
	}
	for (i = 0; i < LENGTH(buttons); i++)
		if (click == buttons[i].click && buttons[i].func && buttons[i].button == ev->button
		&& CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
			buttons[i].func(&buttons[i].arg);
}

void
bstack(Monitor *m)
{
	int i, mh, mx, n, nmaster, sh, tx, ty, w;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	nmaster = MIN(n, m->nmaster);
	if (nmaster == 0) {
		mh = 0;
		ty = m->wy;
	} else if (n > nmaster) {
		mh = m->wh / 2;
		ty = m->wy + mh;
	} else {
		mh = m->wh;
		ty = m->wy;
	}
	sh = m->wh - mh;

	for (i = mx = tx = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		if (i < nmaster) {
			w = (m->ww - mx) / (nmaster - i);
			resize(c, m->wx + mx, m->wy, w - 2 * c->bw,
				mh - 2 * c->bw, 0);
			mx += w;
		} else {
			w = (m->ww - tx) / (n - i);
			resize(c, m->wx + tx, ty, w - 2 * c->bw,
				sh - 2 * c->bw, 0);
			tx += w;
		}
	}
}

void
checkotherwm(void)
{
	xerrorxlib = XSetErrorHandler(xerrorstart);
	/* this causes an error if some other window manager is running */
	XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	XSync(dpy, False);
}

void
cleanup(void)
{
	Arg a = {.ui = ~0};
	Layout foo = { NULL };
	Monitor *m;
	size_t i;

	view(&a);
	selmon->lt[selmon->sellt] = &foo;
	for (m = mons; m; m = m->next)
		while (m->stack)
			unmanage(m->stack, 0);
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	while (mons)
		cleanupmon(mons);
	for (i = 0; i < CurLast; i++)
		drw_cur_free(drw, cursor[i]);
	for (i = 0; i < LENGTH(colors); i++)
		drw_scm_free(scheme[i]);
	free(scheme);
	XDestroyWindow(dpy, wmcheckwin);
	drw_free(drw);
	XSync(dpy, False);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	ipccleanup();
}

void
cleanupmon(Monitor *mon)
{
	Monitor *m;

	if (mon == mons)
		mons = mons->next;
	else {
		for (m = mons; m && m->next != mon; m = m->next);
		m->next = mon->next;
	}
	free(mon);
}

void
clientmessage(XEvent *e)
{
	XClientMessageEvent *cme = &e->xclient;
	Client *c = wintoclient(cme->window);

	if (!c)
		return;
	if (cme->message_type == netatom[NetWMState]) {
		if ((Atom)cme->data.l[1] == netatom[NetWMFullscreen]
		|| (Atom)cme->data.l[2] == netatom[NetWMFullscreen])
			setfullscreen(c, (cme->data.l[0] == 1 /* _NET_WM_STATE_ADD    */
				|| (cme->data.l[0] == 2 /* _NET_WM_STATE_TOGGLE */ && !c->isfullscreen)));
	} else if (cme->message_type == netatom[NetActiveWindow]) {
		if (c != selmon->sel && !c->isurgent)
			seturgent(c, 1);
	}
}

void
configure(Client *c)
{
	XConfigureEvent ce;

	ce.type = ConfigureNotify;
	ce.display = dpy;
	ce.event = c->win;
	ce.window = c->win;
	ce.x = c->x;
	ce.y = c->y;
	ce.width = c->w;
	ce.height = c->h;
	ce.border_width = c->bw;
	ce.above = None;
	ce.override_redirect = False;
	XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}

void
configurenotify(XEvent *e)
{
	Monitor *m;
	Client *c;
	XConfigureEvent *ev = &e->xconfigure;
	int dirty;

	/* TODO: updategeom handling sucks, needs to be simplified */
	if (ev->window == root) {
		if (ev->width <= 0 || ev->height <= 0)
			return;

		dirty = (sw != ev->width || sh != ev->height);
		sw = ev->width;
		sh = ev->height;
		if (updategeom() || dirty) {
			for (m = mons; m; m = m->next) {
				for (c = m->clients; c; c = c->next)
					if (c->isfullscreen)
						resizeclient(c, m->mx, m->my, m->mw, m->mh);
			}
			focus(NULL);
			arrange(NULL);
		}
	}
}

void
configurerequest(XEvent *e)
{
	Client *c;
	Monitor *m;
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	XWindowChanges wc;

	if ((c = wintoclient(ev->window))) {
		if (ev->value_mask & CWBorderWidth)
			c->bw = ev->border_width;
		else if (c->isfloating || !selmon->lt[selmon->sellt]->arrange) {
			m = c->mon;
			if (ev->value_mask & CWX) {
				c->oldx = c->x;
				c->x = m->mx + ev->x;
			}
			if (ev->value_mask & CWY) {
				c->oldy = c->y;
				c->y = m->my + ev->y;
			}
			if (ev->value_mask & CWWidth) {
				c->oldw = c->w;
				c->w = ev->width;
			}
			if (ev->value_mask & CWHeight) {
				c->oldh = c->h;
				c->h = ev->height;
			}
			if ((c->x + c->w) > m->mx + m->mw && c->isfloating)
				c->x = m->mx + (m->mw / 2 - WIDTH(c) / 2); /* center in x direction */
			if ((c->y + c->h) > m->my + m->mh && c->isfloating)
				c->y = m->my + (m->mh / 2 - HEIGHT(c) / 2); /* center in y direction */
			if ((ev->value_mask & (CWX|CWY)) && !(ev->value_mask & (CWWidth|CWHeight)))
				configure(c);
			if (ISVISIBLE(c))
				XMoveResizeWindow(dpy, c->win, c->x, c->y, c->w, c->h);
		} else
			configure(c);
	} else {
		wc.x = ev->x;
		wc.y = ev->y;
		wc.width = ev->width;
		wc.height = ev->height;
		wc.border_width = ev->border_width;
		wc.sibling = ev->above;
		wc.stack_mode = ev->detail;
		XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
	}
	XSync(dpy, False);
}

Monitor *
createmon(void)
{
	Monitor *m;

	m = ecalloc(1, sizeof(Monitor));
	m->tagset[0] = m->tagset[1] = 1;
	m->mfact = mfact;
	m->nmaster = nmaster;
	m->lt[0] = &layouts[0];
	m->lt[1] = &layouts[1 % LENGTH(layouts)];
	return m;
}

void
cyclelayout(const Arg *arg)
{
	Client *c;
	size_t i;

	for (i = 0; i < LENGTH(layouts); i++)
		if (selmon->lt[selmon->sellt] == &layouts[i])
			break;
	if (i == LENGTH(layouts))
		return;
	if (arg && arg->i < 0)
		i = (i + LENGTH(layouts) - 1) % LENGTH(layouts);
	else
		i = (i + 1) % LENGTH(layouts);
	selmon->lt[selmon->sellt] = &layouts[i];
	/* a tiling layout takes back the windows floated by the mouse */
	if (selmon->lt[selmon->sellt]->arrange)
		for (c = selmon->clients; c; c = c->next)
			if (c->mousefloat && !c->isfullscreen)
				c->isfloating = c->mousefloat = 0;
	if (selmon->sel)
		arrange(selmon);
}

void
destroynotify(XEvent *e)
{
	Client *c;
	XDestroyWindowEvent *ev = &e->xdestroywindow;

	if (ev->window == dockwin)
		dockwin = None;
	else if ((c = wintoclient(ev->window)))
		unmanage(c, 1);
}

void
detach(Client *c)
{
	Client **tc;

	for (tc = &c->mon->clients; *tc && *tc != c; tc = &(*tc)->next);
	*tc = c->next;
}

void
detachstack(Client *c)
{
	Client **tc, *t;

	for (tc = &c->mon->stack; *tc && *tc != c; tc = &(*tc)->snext);
	*tc = c->snext;

	if (c == c->mon->sel) {
		for (t = c->mon->stack; t && !ISVISIBLE(t); t = t->snext);
		c->mon->sel = t;
	}
}

Client *
dirtarget(Client *c, int dir)
{
	Client *p, *target = NULL;
	int best = INT_MAX, cbottom, cleft, cright, ctop, cx, cy, dist, dx, dy;

	if (!c || (dir != -1 && dir != 1 && dir != -2 && dir != 2))
		return NULL;

	cx = c->x + WIDTH(c) / 2;
	cy = c->y + HEIGHT(c) / 2;
	cleft = c->x;
	cright = c->x + WIDTH(c);
	ctop = c->y;
	cbottom = c->y + HEIGHT(c);

	for (p = nexttiled(c->mon->clients); p; p = nexttiled(p->next)) {
		if (p == c)
			continue;
		switch (dir) { /* require a window on that side, no wrap */
		case -1: if (p->x + WIDTH(p) > cleft) continue; break;
		case  1: if (p->x < cright) continue; break;
		case -2: if (p->y + HEIGHT(p) > ctop) continue; break;
		case  2: if (p->y < cbottom) continue; break;
		}
		dx = p->x + WIDTH(p) / 2 - cx;
		dy = p->y + HEIGHT(p) / 2 - cy;
		/* primary-axis distance first, perpendicular offset second */
		if (dir == -1 || dir == 1)
			dist = abs(dx) + 2 * abs(dy);
		else
			dist = abs(dy) + 2 * abs(dx);
		if (dist < best) {
			best = dist;
			target = p;
		}
	}
	return target;
}

Monitor *
dirtomon(int dir)
{
	Monitor *m = NULL;

	if (dir > 0) {
		if (!(m = selmon->next))
			m = mons;
	} else if (selmon == mons)
		for (m = mons; m->next; m = m->next);
	else
		for (m = mons; m->next != selmon; m = m->next);
	return m;
}

void
enternotify(XEvent *e)
{
	Client *c;
	Monitor *m;
	XCrossingEvent *ev = &e->xcrossing;

	if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
		return;
	c = wintoclient(ev->window);
	m = c ? c->mon : wintomon(ev->window);
	if (m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
	} else if (!c || c == selmon->sel)
		return;
	focus(c);
}

void
focus(Client *c)
{
	if (!c || !ISVISIBLE(c))
		for (c = selmon->stack; c && !ISVISIBLE(c); c = c->snext);
	if (selmon->sel && selmon->sel != c)
		unfocus(selmon->sel, 0);
	if (c) {
		if (c->mon != selmon)
			selmon = c->mon;
		if (c->isurgent)
			seturgent(c, 0);
		detachstack(c);
		attachstack(c);
		grabbuttons(c, 1);
		XSetWindowBorder(dpy, c->win, scheme[SchemeSel][ColBorder].pixel);
		setfocus(c);
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
	selmon->sel = c;
	publishstate();
}

void
focusdir(const Arg *arg)
{
	Client *target;

	if ((target = dirtarget(selmon->sel, arg->i))) {
		focus(target);
		restack(selmon);
	}
}

/* there are some broken focus acquiring clients needing extra handling */
void
focusin(XEvent *e)
{
	XFocusChangeEvent *ev = &e->xfocus;

	if (selmon->sel && ev->window != selmon->sel->win)
		setfocus(selmon->sel);
}

void
focusmon(const Arg *arg)
{
	Monitor *m;

	if (!mons->next)
		return;
	if ((m = dirtomon(arg->i)) == selmon)
		return;
	unfocus(selmon->sel, 0);
	selmon = m;
	focus(NULL);
}

void
focusstack(const Arg *arg)
{
	Client *c = NULL, *i;

	if (!selmon->sel || (selmon->sel->isfullscreen && lockfullscreen))
		return;
	if (arg->i > 0) {
		for (c = selmon->sel->next; c && !ISVISIBLE(c); c = c->next);
		if (!c)
			for (c = selmon->clients; c && !ISVISIBLE(c); c = c->next);
	} else {
		for (i = selmon->clients; i != selmon->sel; i = i->next)
			if (ISVISIBLE(i))
				c = i;
		if (!c)
			for (; i; i = i->next)
				if (ISVISIBLE(i))
					c = i;
	}
	if (c) {
		focus(c);
		restack(selmon);
	}
}

Atom
getwindowprop(Window w, Atom prop)
{
	int format;
	unsigned long nitems, dl;
	unsigned char *p = NULL;
	Atom da, atom = None;

	if (XGetWindowProperty(dpy, w, prop, 0L, sizeof atom, False, XA_ATOM,
		&da, &format, &nitems, &dl, &p) == Success && p) {
		if (nitems > 0 && format == 32)
			atom = *(long *)p;
		XFree(p);
	}
	return atom;
}

Atom
getatomprop(Client *c, Atom prop)
{
	return getwindowprop(c->win, prop);
}

int
getrootptr(int *x, int *y)
{
	int di;
	unsigned int dui;
	Window dummy;

	return XQueryPointer(dpy, root, &dummy, &dummy, x, y, &di, &di, &dui);
}

long
getstate(Window w)
{
	int format;
	long result = -1;
	unsigned char *p = NULL;
	unsigned long n, extra;
	Atom real;

	if (XGetWindowProperty(dpy, w, wmatom[WMState], 0L, 2L, False, wmatom[WMState],
		&real, &format, &n, &extra, &p) != Success)
		return -1;
	if (n != 0 && format == 32)
		result = *(long *)p;
	XFree(p);
	return result;
}

int
gettextprop(Window w, Atom atom, char *text, unsigned int size)
{
	char **list = NULL;
	int n;
	XTextProperty name;

	if (!text || size == 0)
		return 0;
	text[0] = '\0';
	if (!XGetTextProperty(dpy, w, &name, atom) || !name.nitems)
		return 0;
	if (name.encoding == XA_STRING) {
		snprintf(text, size, "%s", (char *)name.value);
	} else if (XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success) {
		if (n > 0 && *list)
			snprintf(text, size, "%s", *list);
		XFreeStringList(list);
	}
	XFree(name.value);
	return 1;
}

void
gaplessgrid(Monitor *m)
{
	int ch, cn, cols, cw, cx, cy, i, n, rn, rows;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	/* grid dimensions */
	for (cols = 0; cols <= n / 2; cols++)
		if (cols * cols >= n)
			break;
	if (n == 5) /* not 1:2:2, but 2:3 */
		cols = 2;
	rows = n / cols;

	/* window geometries */
	cw = cols ? m->ww / cols : m->ww;
	cn = rn = 0;
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		if (i / rows + 1 > cols - n % cols)
			rows = n / cols + 1;
		ch = m->wh / rows;
		cx = m->wx + cn * cw;
		cy = m->wy + rn * ch;
		resize(c, cx, cy, cw - 2 * c->bw, ch - 2 * c->bw, 0);
		if (++rn >= rows) {
			rn = 0;
			cn++;
		}
	}
}

void
grabbuttons(Client *c, int focused)
{
	updatenumlockmask();
	{
		unsigned int i, j;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		if (!focused)
			XGrabButton(dpy, AnyButton, AnyModifier, c->win, False,
				BUTTONMASK, GrabModeSync, GrabModeSync, None, None);
		for (i = 0; i < LENGTH(buttons); i++)
			if (buttons[i].click == ClkClientWin)
				for (j = 0; j < LENGTH(modifiers); j++)
					XGrabButton(dpy, buttons[i].button,
						buttons[i].mask | modifiers[j],
						c->win, False, BUTTONMASK,
						GrabModeAsync, GrabModeSync, None, None);
	}
}

void
grabkeys(void)
{
	updatenumlockmask();
	{
		size_t i, j;
		int start, end, skip, k;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		KeySym *syms;

		XUngrabKey(dpy, AnyKey, AnyModifier, root);
		XDisplayKeycodes(dpy, &start, &end);
		syms = XGetKeyboardMapping(dpy, start, end - start + 1, &skip);
		if (!syms)
			return;
		for (k = start; k <= end; k++)
			for (i = 0; i < nkeys; i++)
				/* skip modifier codes, we do that ourselves */
				if (keys[i].keysym == syms[(k - start) * skip])
					for (j = 0; j < LENGTH(modifiers); j++)
						XGrabKey(dpy, k,
							 keys[i].mod | modifiers[j],
							 root, True,
							 GrabModeAsync, GrabModeAsync);
		XFree(syms);
	}
}

void
incnmaster(const Arg *arg)
{
	selmon->nmaster = MAX(selmon->nmaster + arg->i, 0);
	arrange(selmon);
}

#ifdef XINERAMA
static int
isuniquegeom(XineramaScreenInfo *unique, size_t n, XineramaScreenInfo *info)
{
	while (n--)
		if (unique[n].x_org == info->x_org && unique[n].y_org == info->y_org
		&& unique[n].width == info->width && unique[n].height == info->height)
			return 0;
	return 1;
}
#endif /* XINERAMA */

void
keypress(XEvent *e)
{
	size_t i;
	KeySym keysym;
	XKeyEvent *ev;

	ev = &e->xkey;
	keysym = XKeycodeToKeysym(dpy, (KeyCode)ev->keycode, 0);
	for (i = 0; i < nkeys; i++)
		if (keysym == keys[i].keysym
		&& CLEANMASK(keys[i].mod) == CLEANMASK(ev->state)
		&& keys[i].func)
			keys[i].func(&(keys[i].arg));
}

void
killclient(const Arg *arg)
{
	(void)arg;
	if (!selmon->sel)
		return;
	if (!sendevent(selmon->sel, wmatom[WMDelete])) {
		XGrabServer(dpy);
		XSetErrorHandler(xerrordummy);
		XSetCloseDownMode(dpy, DestroyAll);
		XKillClient(dpy, selmon->sel->win);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
}

void
manage(Window w, XWindowAttributes *wa)
{
	Client *c, *t = NULL;
	Window trans = None;
	XWindowChanges wc;

	c = ecalloc(1, sizeof(Client));
	c->win = w;
	/* geometry */
	c->x = c->oldx = wa->x;
	c->y = c->oldy = wa->y;
	c->w = c->oldw = wa->width;
	c->h = c->oldh = wa->height;
	c->oldbw = wa->border_width;

	updatetitle(c);
	if (XGetTransientForHint(dpy, w, &trans) && (t = wintoclient(trans))) {
		c->mon = t->mon;
		c->tags = t->tags;
	} else {
		c->mon = selmon;
		applyrules(c);
	}

	if (c->x + WIDTH(c) > c->mon->wx + c->mon->ww)
		c->x = c->mon->wx + c->mon->ww - WIDTH(c);
	if (c->y + HEIGHT(c) > c->mon->wy + c->mon->wh)
		c->y = c->mon->wy + c->mon->wh - HEIGHT(c);
	c->x = MAX(c->x, c->mon->wx);
	c->y = MAX(c->y, c->mon->wy);
	c->bw = borderpx;

	wc.border_width = c->bw;
	XConfigureWindow(dpy, w, CWBorderWidth, &wc);
	XSetWindowBorder(dpy, w, scheme[SchemeNorm][ColBorder].pixel);
	configure(c); /* propagates border_width, if size doesn't change */
	updatewindowtype(c);
	updatesizehints(c);
	updatewmhints(c);
	XSelectInput(dpy, w, EnterWindowMask|FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
	grabbuttons(c, 0);
	if (!c->isfloating)
		c->isfloating = c->oldstate = trans != None || c->isfixed;
	if (c->isfloating)
		XRaiseWindow(dpy, c->win);
	attach(c);
	attachstack(c);
	XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32, PropModeAppend,
		(unsigned char *) &(c->win), 1);
	XMoveResizeWindow(dpy, c->win, c->x + 2 * sw, c->y, c->w, c->h); /* some windows require this */
	setclientstate(c, NormalState);
	if (c->mon == selmon)
		unfocus(selmon->sel, 0);
	c->mon->sel = c;
	arrange(c->mon);
	XMapWindow(dpy, c->win);
	if (dockwin && !c->isfullscreen)
		XRaiseWindow(dpy, dockwin); /* the bar stays above newly mapped windows */
	focus(NULL);
}

void
mappingnotify(XEvent *e)
{
	XMappingEvent *ev = &e->xmapping;

	XRefreshKeyboardMapping(ev);
	if (ev->request == MappingKeyboard)
		grabkeys();
}

void
maprequest(XEvent *e)
{
	static XWindowAttributes wa;
	XMapRequestEvent *ev = &e->xmaprequest;

	if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect)
		return;
	if (getwindowprop(ev->window, netatom[NetWMWindowType]) == netatom[NetWMWindowTypeDock]) {
		dockwin = ev->window; /* docks are unmanaged: no tiling, focus or border */
		XMapRaised(dpy, dockwin);
		return;
	}
	if (!wintoclient(ev->window))
		manage(ev->window, &wa);
}

void
motionnotify(XEvent *e)
{
	static Monitor *mon = NULL;
	Monitor *m;
	XMotionEvent *ev = &e->xmotion;

	if (ev->window != root)
		return;
	if ((m = recttomon(ev->x_root, ev->y_root, 1, 1)) != mon && mon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	mon = m;
}

void
movemouse(const Arg *arg)
{
	int x, y, ocx, ocy, nx, ny;
	Client *c;
	Monitor *m;
	XEvent ev;
	Time lasttime = 0;

	(void)arg;
	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support moving fullscreen windows by mouse */
		return;
	restack(selmon);
	ocx = c->x;
	ocy = c->y;
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, cursor[CurMove]->cursor, CurrentTime) != GrabSuccess)
		return;
	if (!getrootptr(&x, &y))
		return;
	do {
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nx = ocx + (ev.xmotion.x - x);
			ny = ocy + (ev.xmotion.y - y);
			if (abs(selmon->wx - nx) < snap)
				nx = selmon->wx;
			else if (abs((selmon->wx + selmon->ww) - (nx + WIDTH(c))) < snap)
				nx = selmon->wx + selmon->ww - WIDTH(c);
			if (abs(selmon->wy - ny) < snap)
				ny = selmon->wy;
			else if (abs((selmon->wy + selmon->wh) - (ny + HEIGHT(c))) < snap)
				ny = selmon->wy + selmon->wh - HEIGHT(c);
			if (!c->isfloating && selmon->lt[selmon->sellt]->arrange
			&& (abs(nx - c->x) > snap || abs(ny - c->y) > snap)) {
				togglefloating(NULL);
				c->mousefloat = c->isfloating;
			}
			if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
				resize(c, nx, ny, c->w, c->h, 1);
			break;
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

Client *
nexttiled(Client *c)
{
	for (; c && (c->isfloating || !ISVISIBLE(c)); c = c->next);
	return c;
}

static float
vweight(const Client *c)
{
	return c->vfact > 0.0f ? c->vfact : 1.0f;
}

void
pop(Client *c)
{
	detach(c);
	attach(c);
	focus(c);
	arrange(c->mon);
}

void
propertynotify(XEvent *e)
{
	Client *c;
	Window trans;
	XPropertyEvent *ev = &e->xproperty;

	if (ev->state == PropertyDelete)
		return; /* ignore */
	else if ((c = wintoclient(ev->window))) {
		switch(ev->atom) {
		default: break;
		case XA_WM_TRANSIENT_FOR:
			if (!c->isfloating && (XGetTransientForHint(dpy, c->win, &trans)) &&
				(c->isfloating = (wintoclient(trans)) != NULL))
				arrange(c->mon);
			break;
		case XA_WM_NORMAL_HINTS:
			c->hintsvalid = 0;
			break;
		case XA_WM_HINTS:
			updatewmhints(c);
			break;
		}
		if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName])
			updatetitle(c);
		if (ev->atom == netatom[NetWMWindowType])
			updatewindowtype(c);
	}
}

static int
jsonappend(char *buf, size_t size, int n, const char *fmt, ...)
{
	va_list ap;
	int len;

	if (n < 0 || (size_t)n >= size)
		return -1;
	va_start(ap, fmt);
	len = vsnprintf(buf + n, size - (size_t)n, fmt, ap);
	va_end(ap);
	if (len < 0 || (size_t)len >= size - (size_t)n)
		return -1;
	return n + len;
}

static int
jsonescape(char *buf, size_t size, int n, const char *s)
{
	if (n < 0 || (size_t)n >= size)
		return -1;
	for (; *s; s++) {
		unsigned char ch = (unsigned char)*s;
		size_t need = (ch == '"' || ch == '\\') ? 2 : 1;

		if (size - (size_t)n <= need)
			return -1;
		if (ch == '"' || ch == '\\') {
			buf[n++] = '\\';
			buf[n++] = (char)ch;
		} else {
			buf[n++] = (ch < 0x20) ? ' ' : (char)ch;
		}
	}
	buf[n] = '\0';
	return n;
}

static int
jsonstr(char *buf, size_t size, int n, const char *s)
{
	n = jsonappend(buf, size, n, "\"");
	n = jsonescape(buf, size, n, s);
	return jsonappend(buf, size, n, "\"");
}

void
publishstate(void)
{
	char json[4096], path[PATH_MAX], tmp[PATH_MAX + 16];
	static char last[sizeof json];
	Client *c;
	const char *dir;
	unsigned int i, occ = 0;
	ssize_t w;
	size_t off, total;
	int fd, n;

	if (!selmon)
		return;
	dir = getenv("XDG_RUNTIME_DIR");
	if (!dir || !*dir)
		dir = "/tmp";
	if (snprintf(path, sizeof(path), "%s/dwm-bar.json", dir) >= (int)sizeof(path))
		return;

	for (c = selmon->clients; c; c = c->next)
		occ |= c->tags;
	n = jsonappend(json, sizeof(json), 0, "{\"sel\":%u,\"occ\":%u,\"tags\":[",
		selmon->tagset[selmon->seltags], occ);
	for (i = 0; i < LENGTH(tags); i++) {
		if (i)
			n = jsonappend(json, sizeof(json), n, ",");
		n = jsonstr(json, sizeof(json), n, tags[i]);
	}
	n = jsonappend(json, sizeof(json), n, "],\"title\":");
	n = jsonstr(json, sizeof(json), n, selmon->sel ? selmon->sel->name : "");
	n = jsonappend(json, sizeof(json), n, ",\"theme\":{\"background\":");
	n = jsonstr(json, sizeof(json), n, theme_background);
	n = jsonappend(json, sizeof(json), n, ",\"divider\":");
	n = jsonstr(json, sizeof(json), n, theme_divider);
	n = jsonappend(json, sizeof(json), n, ",\"text\":");
	n = jsonstr(json, sizeof(json), n, theme_text);
	n = jsonappend(json, sizeof(json), n, ",\"muted\":");
	n = jsonstr(json, sizeof(json), n, theme_muted);
	n = jsonappend(json, sizeof(json), n, ",\"occupied\":");
	n = jsonstr(json, sizeof(json), n, theme_occupied);
	n = jsonappend(json, sizeof(json), n, ",\"accent\":");
	n = jsonstr(json, sizeof(json), n, theme_accent);
	n = jsonappend(json, sizeof(json), n, ",\"accentText\":");
	n = jsonstr(json, sizeof(json), n, theme_accent_text);
	n = jsonappend(json, sizeof(json), n, ",\"fontFamily\":");
	n = jsonstr(json, sizeof(json), n, theme_font_family);
	n = jsonappend(json, sizeof(json), n, ",\"fontFallback\":");
	n = jsonstr(json, sizeof(json), n, theme_font_fallback);
	n = jsonappend(json, sizeof(json), n,
		",\"fontSize\":%d,\"titleSize\":%d,\"barHeight\":%u}}",
		theme_font_size, theme_title_size, barheight);
	if (n < 0)
		return;
	if (strcmp(json, last) == 0)
		return;

	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp))
		return;
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd == -1)
		return;
	total = (size_t)n;
	off = 0;
	while (off < total) {
		w = write(fd, json + off, total - off);
		if (w <= 0) {
			close(fd);
			unlink(tmp);
			return;
		}
		off += (size_t)w;
	}
	if (close(fd) == -1 || rename(tmp, path) == -1) {
		unlink(tmp);
		return;
	}
	memcpy(last, json, total + 1);
}

void
ipcaccept(void)
{
	int fd, slot;

	while ((fd = accept(ipcfd, NULL, NULL)) != -1) {
		for (slot = 0; slot < IPC_CLIENTS; slot++)
			if (ipcclient[slot] == -1)
				break;
		if (slot == IPC_CLIENTS) {
			close(fd);
			continue;
		}
		fcntl(fd, F_SETFD, FD_CLOEXEC);
		fcntl(fd, F_SETFL, O_NONBLOCK);
		ipcclient[slot] = fd;
		ipclen[slot] = 0;
	}
}

void
ipccleanup(void)
{
	int slot;

	for (slot = 0; slot < IPC_CLIENTS; slot++) {
		if (ipcclient[slot] == -1)
			continue;
		close(ipcclient[slot]);
		ipcclient[slot] = -1;
	}
	if (ipcfd != -1) {
		close(ipcfd);
		ipcfd = -1;
	}
	if (ipcpath[0])
		unlink(ipcpath);
	ipcpath[0] = '\0';
}

void
ipccommand(char *line)
{
	unsigned int n;
	char extra;

	if (sscanf(line, " view %u %c", &n, &extra) != 1 || n < 1 || n > LENGTH(tags))
		return;
	view(&(Arg){.ui = 1u << (n - 1)});
}

void
ipcread(int slot)
{
	char *buf = ipcbuf[slot];
	size_t i, start, *len = &ipclen[slot];
	ssize_t n;

	n = read(ipcclient[slot], buf + *len, IPC_BUFSIZE - 1 - *len);
	if (n < 0 && (errno == EAGAIN || errno == EINTR))
		return;
	if (n <= 0) {
		close(ipcclient[slot]);
		ipcclient[slot] = -1;
		*len = 0;
		return;
	}
	*len += (size_t)n;
	buf[*len] = '\0';
	for (start = 0, i = 0; i < *len; i++) {
		if (buf[i] != '\n')
			continue;
		buf[i] = '\0';
		ipccommand(buf + start);
		start = i + 1;
	}
	if (start > 0) {
		*len -= start;
		memmove(buf, buf + start, *len);
	} else if (*len == IPC_BUFSIZE - 1)
		*len = 0; /* drop overlong lines */
}

void
ipcsetup(void)
{
	struct sockaddr_un sa;
	const char *dir;

	dir = getenv("XDG_RUNTIME_DIR");
	if (!dir || !*dir)
		dir = "/tmp";
	if (snprintf(ipcpath, sizeof(ipcpath), "%s/dwm.sock", dir) >= (int)sizeof(ipcpath)) {
		ipcpath[0] = '\0';
		return;
	}
	if (strlen(ipcpath) >= sizeof(sa.sun_path)) {
		fprintf(stderr, "dwm: ipc: socket path too long\n");
		ipcpath[0] = '\0';
		return;
	}
	memset(&sa, 0, sizeof sa);
	sa.sun_family = AF_UNIX;
	strcpy(sa.sun_path, ipcpath);
	ipcfd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (ipcfd == -1) {
		fprintf(stderr, "dwm: ipc: socket: %s\n", strerror(errno));
		return;
	}
	fcntl(ipcfd, F_SETFD, FD_CLOEXEC);
	fcntl(ipcfd, F_SETFL, O_NONBLOCK);
	unlink(ipcpath);
	if (bind(ipcfd, (struct sockaddr *)&sa, sizeof sa) == -1
	|| chmod(ipcpath, 0600) == -1
	|| listen(ipcfd, IPC_CLIENTS) == -1) {
		fprintf(stderr, "dwm: ipc: %s: %s\n", ipcpath, strerror(errno));
		ipccleanup();
	}
}

void
quit(const Arg *arg)
{
	restart = arg->i != 0;
	running = 0;
}

Monitor *
recttomon(int x, int y, int w, int h)
{
	Monitor *m, *r = selmon;
	int a, area = 0;

	for (m = mons; m; m = m->next)
		if ((a = INTERSECT(x, y, w, h, m)) > area) {
			area = a;
			r = m;
		}
	return r;
}

void
resize(Client *c, int x, int y, int w, int h, int interact)
{
	if (applysizehints(c, &x, &y, &w, &h, interact))
		resizeclient(c, x, y, w, h);
}

void
resizeclient(Client *c, int x, int y, int w, int h)
{
	XWindowChanges wc;

	c->oldx = c->x; c->x = wc.x = x;
	c->oldy = c->y; c->y = wc.y = y;
	c->oldw = c->w; c->w = wc.width = w;
	c->oldh = c->h; c->h = wc.height = h;
	wc.border_width = c->bw;
	XConfigureWindow(dpy, c->win, CWX|CWY|CWWidth|CWHeight|CWBorderWidth, &wc);
	configure(c);
	XSync(dpy, False);
}

void
resizemouse(const Arg *arg)
{
	int ocx, ocy, nw, nh;
	Client *c;
	Monitor *m;
	XEvent ev;
	Time lasttime = 0;

	(void)arg;
	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support resizing fullscreen windows by mouse */
		return;
	restack(selmon);
	ocx = c->x;
	ocy = c->y;
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, cursor[CurResize]->cursor, CurrentTime) != GrabSuccess)
		return;
	XWarpPointer(dpy, None, c->win, 0, 0, 0, 0, c->w + c->bw - 1, c->h + c->bw - 1);
	do {
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nw = MAX(ev.xmotion.x - ocx - 2 * c->bw + 1, 1);
			nh = MAX(ev.xmotion.y - ocy - 2 * c->bw + 1, 1);
			if (c->mon->wx + nw >= selmon->wx && c->mon->wx + nw <= selmon->wx + selmon->ww
			&& c->mon->wy + nh >= selmon->wy && c->mon->wy + nh <= selmon->wy + selmon->wh)
			{
				if (!c->isfloating && selmon->lt[selmon->sellt]->arrange
				&& (abs(nw - c->w) > snap || abs(nh - c->h) > snap)) {
					togglefloating(NULL);
					c->mousefloat = c->isfloating;
				}
			}
			if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
				resize(c, c->x, c->y, nw, nh, 1);
			break;
		}
	} while (ev.type != ButtonRelease);
	XWarpPointer(dpy, None, c->win, 0, 0, 0, 0, c->w + c->bw - 1, c->h + c->bw - 1);
	XUngrabPointer(dpy, CurrentTime);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

void
resizestep(const Arg *arg)
{
	Client *c, *p, *partner = NULL, *prev = NULL;
	Monitor *m;
	float a, b, d;
	int first, grow, i, last, n, nmaster;

	if (!(c = selmon->sel) || c->isfullscreen || c->isfloating)
		return;
	m = c->mon;
	if (m->lt[m->sellt]->arrange != tile) /* tiling only */
		return;

	for (n = 0, p = nexttiled(m->clients); p; p = nexttiled(p->next), n++);
	nmaster = MIN(n, m->nmaster);

	if (arg->i == -1 || arg->i == 1) {
		/* horizontal: master/stack split, both sides must exist */
		if (nmaster == 0 || n <= nmaster)
			return;
		m->mfact += arg->i == 1 ? MFACTSTEP : -MFACTSTEP;
		if (m->mfact < 0.05f)
			m->mfact = 0.05f;
		else if (m->mfact > 0.95f)
			m->mfact = 0.95f;
		arrange(m);
		return;
	}

	if (arg->i != -2 && arg->i != 2)
		return;

	/* locate the focused window and its predecessor in its column */
	for (i = 0, p = nexttiled(m->clients); p && p != c; p = nexttiled(p->next), i++)
		prev = p;
	if (!p)
		return;
	if (i < nmaster) {
		first = 0;
		last = nmaster - 1;
	} else {
		first = nmaster;
		last = n - 1;
	}
	if (first == last)
		return;

	/*
	 * Up/Down move the nearest horizontal boundary in that direction.
	 * At the column edge, use the boundary on the other side so the
	 * arrow still has an effect with two or more windows.
	 */
	if (arg->i == -2) {
		if (i > first) { /* grow focused, shrink the window above */
			partner = prev;
			grow = 1;
		} else {         /* top: shrink focused, grow the window below */
			partner = nexttiled(c->next);
			grow = 0;
		}
	} else {
		if (i < last) {  /* grow focused, shrink the window below */
			partner = nexttiled(c->next);
			grow = 1;
		} else {         /* bottom: shrink focused, grow the window above */
			partner = prev;
			grow = 0;
		}
	}
	if (!partner)
		return;

	a = vweight(c);
	b = vweight(partner);
	d = MIN(VFACTSTEP, (grow ? b : a) - VFACTMIN);
	if (d <= 0.0f)
		return;
	c->vfact = a + (grow ? d : -d);
	partner->vfact = b - (grow ? d : -d);
	arrange(m);
}

void
restack(Monitor *m)
{
	Client *c;
	XEvent ev;
	XWindowChanges wc;

	if (!m->sel)
		return;
	if (m->sel->isfloating || !m->lt[m->sellt]->arrange)
		XRaiseWindow(dpy, m->sel->win);
	if (m->lt[m->sellt]->arrange) {
		wc.stack_mode = Below;
		for (c = m->stack; c; c = c->snext)
			if (!c->isfloating && ISVISIBLE(c))
				XConfigureWindow(dpy, c->win, CWStackMode, &wc);
	}
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void
run(void)
{
	XEvent ev;
	fd_set fds;
	char buf[16];
	int i, maxfd;
	int xfd = ConnectionNumber(dpy);

	/* main event loop */
	XSync(dpy, False);
	while (running) {
		if (!XPending(dpy)) {
			FD_ZERO(&fds);
			FD_SET(xfd, &fds);
			FD_SET(sigpipe[0], &fds);
			maxfd = xfd > sigpipe[0] ? xfd : sigpipe[0];
			if (ipcfd != -1) {
				FD_SET(ipcfd, &fds);
				if (ipcfd > maxfd)
					maxfd = ipcfd;
			}
			for (i = 0; i < IPC_CLIENTS; i++) {
				if (ipcclient[i] == -1)
					continue;
				FD_SET(ipcclient[i], &fds);
				if (ipcclient[i] > maxfd)
					maxfd = ipcclient[i];
			}
			if (select(maxfd + 1, &fds, NULL, NULL, NULL) < 0) {
				if (errno == EINTR)
					continue; /* re-check running/restart after a signal */
				die("dwm: select failed:");
			}
			if (FD_ISSET(sigpipe[0], &fds))
				while (read(sigpipe[0], buf, sizeof(buf)) > 0);
			if (ipcfd != -1 && FD_ISSET(ipcfd, &fds))
				ipcaccept();
			for (i = 0; i < IPC_CLIENTS; i++)
				if (ipcclient[i] != -1 && FD_ISSET(ipcclient[i], &fds))
					ipcread(i);
		}
		while (running && XPending(dpy)) {
			XNextEvent(dpy, &ev);
			if (handler[ev.type])
				handler[ev.type](&ev); /* call handler */
		}
	}
}

void
runautostart(void)
{
	char path[PATH_MAX];
	const char *home = getenv("HOME");
	int len;

	if (!home)
		return;
	/* reject a truncated path */
	len = snprintf(path, sizeof(path), "%s/Documentos/GitHub/.dotfiles/scripts/autostart.sh", home);
	if (len < 0 || (size_t)len >= sizeof(path))
		return;
	if (access(path, X_OK) != 0) /* missing or not executable */
		return;
	if (fork() == 0) { /* child: detach and run the hook */
		setsid();
		execl("/bin/sh", "sh", "-c", path, (char *)NULL);
		_exit(1);
	}
}

void
scan(void)
{
	unsigned int i, num;
	Window d1, d2, *wins = NULL;
	XWindowAttributes wa;

	if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
		for (i = 0; i < num; i++) {
			if (!XGetWindowAttributes(dpy, wins[i], &wa)
			|| wa.override_redirect || XGetTransientForHint(dpy, wins[i], &d1))
				continue;
			if (getwindowprop(wins[i], netatom[NetWMWindowType]) == netatom[NetWMWindowTypeDock]) {
				dockwin = wins[i]; /* already mapped: keep it above the stack */
				continue;
			}
			if (wa.map_state == IsViewable || getstate(wins[i]) == IconicState)
				manage(wins[i], &wa);
		}
		for (i = 0; i < num; i++) { /* now the transients */
			if (!XGetWindowAttributes(dpy, wins[i], &wa))
				continue;
			if (XGetTransientForHint(dpy, wins[i], &d1)
			&& (wa.map_state == IsViewable || getstate(wins[i]) == IconicState))
				manage(wins[i], &wa);
		}
		if (wins)
			XFree(wins);
	}
}

void
sendmon(Client *c, Monitor *m)
{
	if (c->mon == m)
		return;
	unfocus(c, 1);
	detach(c);
	detachstack(c);
	c->mon = m;
	c->tags = m->tagset[m->seltags]; /* assign tags of target monitor */
	attach(c);
	attachstack(c);
	if (c->isfullscreen)
		resizeclient(c, m->mx, m->my, m->mw, m->mh);
	focus(NULL);
	arrange(NULL);
}

void
setclientstate(Client *c, long state)
{
	long data[] = { state, None };

	XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
		PropModeReplace, (unsigned char *)data, 2);
}

int
sendevent(Client *c, Atom proto)
{
	int n;
	Atom *protocols;
	int exists = 0;
	XEvent ev;

	if (XGetWMProtocols(dpy, c->win, &protocols, &n)) {
		while (!exists && n--)
			exists = protocols[n] == proto;
		XFree(protocols);
	}
	if (exists) {
		ev.type = ClientMessage;
		ev.xclient.window = c->win;
		ev.xclient.message_type = wmatom[WMProtocols];
		ev.xclient.format = 32;
		ev.xclient.data.l[0] = proto;
		ev.xclient.data.l[1] = CurrentTime;
		XSendEvent(dpy, c->win, False, NoEventMask, &ev);
	}
	return exists;
}

void
setfocus(Client *c)
{
	if (!c->neverfocus)
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
	XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *)&c->win, 1);
	sendevent(c, wmatom[WMTakeFocus]);
}

void
setfullscreen(Client *c, int fullscreen)
{
	if (fullscreen && !c->isfullscreen) {
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
			PropModeReplace, (unsigned char*)&netatom[NetWMFullscreen], 1);
		c->isfullscreen = 1;
		c->oldstate = c->isfloating;
		c->oldbw = c->bw;
		c->bw = 0;
		c->isfloating = 1;
		resizeclient(c, c->mon->mx, c->mon->my, c->mon->mw, c->mon->mh);
		XRaiseWindow(dpy, c->win);
	} else if (!fullscreen && c->isfullscreen){
		XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
			PropModeReplace, (unsigned char*)0, 0);
		c->isfullscreen = 0;
		c->isfloating = c->oldstate;
		c->bw = c->oldbw;
		c->x = c->oldx;
		c->y = c->oldy;
		c->w = c->oldw;
		c->h = c->oldh;
		resizeclient(c, c->x, c->y, c->w, c->h);
		arrange(c->mon);
	}
}

void
setlayout(const Arg *arg)
{
	Client *c;

	if (!arg || !arg->v || arg->v != selmon->lt[selmon->sellt])
		selmon->sellt ^= 1;
	if (arg && arg->v)
		selmon->lt[selmon->sellt] = (Layout *)arg->v;
	/* a tiling layout takes back the windows floated by the mouse */
	if (selmon->lt[selmon->sellt]->arrange)
		for (c = selmon->clients; c; c = c->next)
			if (c->mousefloat && !c->isfullscreen)
				c->isfloating = c->mousefloat = 0;
	if (selmon->sel)
		arrange(selmon);
}

void
setup(void)
{
	Monitor *m;
	size_t i;
	XSetWindowAttributes wa;
	Atom utf8string;
	struct sigaction sa;

	/* do not transform children into zombies when they terminate */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NOCLDSTOP | SA_NOCLDWAIT | SA_RESTART;
	sa.sa_handler = SIG_IGN;
	sigaction(SIGCHLD, &sa, NULL);

	/* clean up any zombies (inherited from .xinitrc etc) immediately */
	while (waitpid(-1, NULL, WNOHANG) > 0);

	/* SIGHUP restarts, SIGTERM quits cleanly */
	if (pipe(sigpipe) == -1)
		die("dwm: pipe failed:");
	if (fcntl(sigpipe[0], F_SETFD, FD_CLOEXEC) == -1
	|| fcntl(sigpipe[1], F_SETFD, FD_CLOEXEC) == -1
	|| fcntl(sigpipe[0], F_SETFL, O_NONBLOCK) == -1
	|| fcntl(sigpipe[1], F_SETFL, O_NONBLOCK) == -1)
		die("dwm: fcntl failed:");
	sigwrite = sigpipe[1];
	signal(SIGHUP, sighup);
	signal(SIGTERM, sigterm);

	/* init screen */
	screen = DefaultScreen(dpy);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	root = RootWindow(dpy, screen);
	drw = drw_create(dpy, screen);
	updategeom();
	/* init atoms */
	utf8string = XInternAtom(dpy, "UTF8_STRING", False);
	wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
	wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
	wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
	netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
	netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
	netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
	netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
	netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
	netatom[NetWMFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
	netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
	netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
	netatom[NetWMWindowTypeDock] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
	netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
	/* init cursors */
	cursor[CurNormal] = drw_cur_create(drw, XC_left_ptr);
	cursor[CurResize] = drw_cur_create(drw, XC_sizing);
	cursor[CurMove] = drw_cur_create(drw, XC_fleur);
	/* load TOML configuration, falling back to config.h */
	loadconfig();
	/* themes.toml may override the reserved bar height */
	for (m = mons; m; m = m->next)
		updatebarpos(m);
	/* init appearance */
	scheme = ecalloc(LENGTH(colors), sizeof(Clr *));
	for (i = 0; i < LENGTH(colors); i++)
		scheme[i] = drw_scm_create(drw, colors[i], LENGTH(colors[i]));
	/* supporting window for NetWMCheck */
	wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], utf8string, 8,
		PropModeReplace, (unsigned char *) "dwm", 3);
	XChangeProperty(dpy, root, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	/* EWMH support per view */
	XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
		PropModeReplace, (unsigned char *) netatom, NetLast);
	XDeleteProperty(dpy, root, netatom[NetClientList]);
	/* select events */
	wa.cursor = cursor[CurNormal]->cursor;
	wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask
		|ButtonPressMask|PointerMotionMask|EnterWindowMask
		|LeaveWindowMask|StructureNotifyMask|PropertyChangeMask;
	XChangeWindowAttributes(dpy, root, CWEventMask|CWCursor, &wa);
	XSelectInput(dpy, root, wa.event_mask);
	grabkeys();
	focus(NULL);
	ipcsetup();
}

void
seturgent(Client *c, int urg)
{
	XWMHints *wmh;

	c->isurgent = urg;
	if (!(wmh = XGetWMHints(dpy, c->win)))
		return;
	wmh->flags = urg ? (wmh->flags | XUrgencyHint) : (wmh->flags & ~XUrgencyHint);
	XSetWMHints(dpy, c->win, wmh);
	XFree(wmh);
}

void
showhide(Client *c)
{
	if (!c)
		return;
	if (ISVISIBLE(c)) {
		/* show clients top down */
		XMoveResizeWindow(dpy, c->win, c->x, c->y, c->w, c->h);
		if ((!c->mon->lt[c->mon->sellt]->arrange || c->isfloating) && !c->isfullscreen)
			resize(c, c->x, c->y, c->w, c->h, 0);
		showhide(c->snext);
	} else {
		/* hide clients bottom up */
		showhide(c->snext);
		XMoveWindow(dpy, c->win, WIDTH(c) * -2, c->y);
	}
}

void
sighup(int unused)
{
	char c = 0;

	(void)unused;
	restart = 1;
	running = 0;
	if (write(sigwrite, &c, 1) < 0) {
		/* pipe full: run() still sees running == 0 */
	}
}

void
sigterm(int unused)
{
	char c = 0;

	(void)unused;
	restart = 0;
	running = 0;
	if (write(sigwrite, &c, 1) < 0) {
		/* pipe full: run() still sees running == 0 */
	}
}

void
spawn(const Arg *arg)
{
	struct sigaction sa;
	pid_t pid;

	if ((pid = fork()) == -1) {
		fprintf(stderr, "dwm: fork failed: %s\n", strerror(errno));
		return;
	}
	if (pid == 0) {
		if (dpy)
			close(ConnectionNumber(dpy));
		setsid();

		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		sa.sa_handler = SIG_DFL;
		sigaction(SIGCHLD, &sa, NULL);

		execvp(((char **)arg->v)[0], (char **)arg->v);
		die("dwm: execvp '%s' failed:", ((char **)arg->v)[0]);
	}
}

void
swapdir(const Arg *arg)
{
	Client *sel, *target, *selnext, *targetnext;
	Client **sp, **tp;

	if (!(sel = selmon->sel) || sel->isfloating || sel->isfullscreen)
		return;
	target = dirtarget(sel, arg->i);
	if (!target || target == sel || target->isfloating || target->isfullscreen)
		return;

	for (sp = &selmon->clients; *sp && *sp != sel; sp = &(*sp)->next);
	for (tp = &selmon->clients; *tp && *tp != target; tp = &(*tp)->next);
	if (!*sp || !*tp)
		return;

	/* keep both successor links before relinking either node */
	selnext = sel->next;
	targetnext = target->next;

	if (selnext == target) {
		*sp = target;
		sel->next = targetnext;
		target->next = sel;
	} else if (targetnext == sel) {
		*tp = sel;
		target->next = selnext;
		sel->next = target;
	} else {
		*sp = target;
		target->next = selnext;
		*tp = sel;
		sel->next = targetnext;
	}
	focus(sel);
	arrange(selmon);
	restack(selmon);
}

void
tag(const Arg *arg)
{
	if (selmon->sel && arg->ui & TAGMASK) {
		selmon->sel->tags = arg->ui & TAGMASK;
		focus(NULL);
		arrange(selmon);
	}
}

void
tagmon(const Arg *arg)
{
	if (!selmon->sel || !mons->next)
		return;
	sendmon(selmon->sel, dirtomon(arg->i));
}

void
tile(Monitor *m)
{
	int h, i, mw, my, n, nmaster, ty;
	float mrem, srem;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	nmaster = MIN(n, m->nmaster);
	if (n > m->nmaster)
		mw = m->nmaster ? m->ww * m->mfact : 0;
	else
		mw = m->ww;

	/* normalize weights per column */
	mrem = srem = 0.0f;
	for (i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++)
		if (i < nmaster)
			mrem += vweight(c);
		else
			srem += vweight(c);

	for (i = my = ty = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
		float w = vweight(c);

		if (i < nmaster) {
			if (i == nmaster - 1)
				h = m->wh - my;
			else
				h = (int)((m->wh - my) * w / mrem);
			mrem -= w;
			resize(c, m->wx, m->wy + my, mw - (2*c->bw), h - (2*c->bw), 0);
			my += HEIGHT(c);
		} else {
			if (i == n - 1)
				h = m->wh - ty;
			else
				h = (int)((m->wh - ty) * w / srem);
			srem -= w;
			resize(c, m->wx + mw, m->wy + ty, m->ww - mw - (2*c->bw), h - (2*c->bw), 0);
			ty += HEIGHT(c);
		}
	}
}

void
togglefloating(const Arg *arg)
{
	int wasfloating;

	(void)arg;
	if (!selmon->sel)
		return;
	if (selmon->sel->isfullscreen) /* no support for fullscreen windows */
		return;
	wasfloating = selmon->sel->isfloating;
	selmon->sel->isfloating = !wasfloating || selmon->sel->isfixed;
	selmon->sel->mousefloat = !wasfloating && selmon->sel->isfloating;
	if (selmon->sel->isfloating)
		resize(selmon->sel, selmon->sel->x, selmon->sel->y,
			selmon->sel->w, selmon->sel->h, 0);
	arrange(selmon);
}

void
togglefullscreen(const Arg *arg)
{
	(void)arg;
	if (selmon->sel)
		setfullscreen(selmon->sel, !selmon->sel->isfullscreen);
}

void
toggletag(const Arg *arg)
{
	unsigned int newtags;

	if (!selmon->sel)
		return;
	newtags = selmon->sel->tags ^ (arg->ui & TAGMASK);
	if (newtags) {
		selmon->sel->tags = newtags;
		focus(NULL);
		arrange(selmon);
	}
}

void
toggleview(const Arg *arg)
{
	unsigned int newtagset = selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK);

	if (newtagset) {
		selmon->tagset[selmon->seltags] = newtagset;
		focus(NULL);
		arrange(selmon);
	}
}

void
unfocus(Client *c, int setfocus)
{
	if (!c)
		return;
	grabbuttons(c, 0);
	XSetWindowBorder(dpy, c->win, scheme[SchemeNorm][ColBorder].pixel);
	if (setfocus) {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
}

void
unmanage(Client *c, int destroyed)
{
	Monitor *m = c->mon;
	XWindowChanges wc;

	detach(c);
	detachstack(c);
	if (!destroyed) {
		wc.border_width = c->oldbw;
		XGrabServer(dpy); /* avoid race conditions */
		XSetErrorHandler(xerrordummy);
		XSelectInput(dpy, c->win, NoEventMask);
		XConfigureWindow(dpy, c->win, CWBorderWidth, &wc); /* restore border */
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		setclientstate(c, WithdrawnState);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
	free(c);
	focus(NULL);
	updateclientlist();
	arrange(m);
}

void
unmapnotify(XEvent *e)
{
	Client *c;
	XUnmapEvent *ev = &e->xunmap;

	if ((c = wintoclient(ev->window))) {
		if (ev->send_event)
			setclientstate(c, WithdrawnState);
		else
			unmanage(c, 0);
	}
}

void
updatebarpos(Monitor *m)
{
	/* shortcut: the bar lives on the primary screen but every monitor reserves it */
	if (m->mh <= (int)barheight) { /* keep a non-negative window area */
		m->wy = m->my;
		m->wh = m->mh;
		return;
	}
	m->wy = m->my + barheight;
	m->wh = m->mh - barheight;
}

void
updateclientlist(void)
{
	Client *c;
	Monitor *m;

	XDeleteProperty(dpy, root, netatom[NetClientList]);
	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			XChangeProperty(dpy, root, netatom[NetClientList],
				XA_WINDOW, 32, PropModeAppend,
				(unsigned char *) &(c->win), 1);
}

int
updategeom(void)
{
	int dirty = 0;

#ifdef XINERAMA
	if (XineramaIsActive(dpy)) {
		int i, j, n, nn;
		Client *c;
		Monitor *m;
		XineramaScreenInfo *info = XineramaQueryScreens(dpy, &nn);
		XineramaScreenInfo *unique = NULL;

		for (n = 0, m = mons; m; m = m->next, n++);
		/* only consider unique geometries as separate screens */
		unique = ecalloc(nn, sizeof(XineramaScreenInfo));
		for (i = 0, j = 0; i < nn; i++)
			if (isuniquegeom(unique, j, &info[i]))
				memcpy(&unique[j++], &info[i], sizeof(XineramaScreenInfo));
		XFree(info);
		nn = j;

		/* new monitors if nn > n */
		for (i = n; i < nn; i++) {
			for (m = mons; m && m->next; m = m->next);
			if (m)
				m->next = createmon();
			else
				mons = createmon();
		}
		for (i = 0, m = mons; i < nn && m; m = m->next, i++)
			if (i >= n
			|| unique[i].x_org != m->mx || unique[i].y_org != m->my
			|| unique[i].width != m->mw || unique[i].height != m->mh)
			{
				dirty = 1;
				m->num = i;
				m->mx = m->wx = unique[i].x_org;
				m->my = m->wy = unique[i].y_org;
				m->mw = m->ww = unique[i].width;
				m->mh = m->wh = unique[i].height;
				updatebarpos(m);
			}
		/* removed monitors if n > nn */
		for (i = nn; i < n; i++) {
			for (m = mons; m && m->next; m = m->next);
			while ((c = m->clients)) {
				dirty = 1;
				m->clients = c->next;
				detachstack(c);
				c->mon = mons;
				attach(c);
				attachstack(c);
			}
			if (m == selmon)
				selmon = mons;
			cleanupmon(m);
		}
		free(unique);
	} else
#endif /* XINERAMA */
	{ /* default monitor setup */
		if (!mons)
			mons = createmon();
		if (mons->mw != sw || mons->mh != sh) {
			dirty = 1;
			mons->mw = mons->ww = sw;
			mons->mh = mons->wh = sh;
			updatebarpos(mons);
		}
	}
	if (dirty) {
		selmon = mons;
		selmon = wintomon(root);
	}
	return dirty;
}

void
updatenumlockmask(void)
{
	unsigned int i;
	int j;
	XModifierKeymap *modmap;

	numlockmask = 0;
	if (!(modmap = XGetModifierMapping(dpy)))
		return;
	for (i = 0; i < 8; i++)
		for (j = 0; j < modmap->max_keypermod; j++)
			if (modmap->modifiermap[i * modmap->max_keypermod + j]
				== XKeysymToKeycode(dpy, XK_Num_Lock))
				numlockmask = (1 << i);
	XFreeModifiermap(modmap);
}

void
updatesizehints(Client *c)
{
	long msize;
	XSizeHints size;

	if (!XGetWMNormalHints(dpy, c->win, &size, &msize))
		/* size is uninitialized, ensure that size.flags aren't used */
		size.flags = PSize;
	if (size.flags & PBaseSize) {
		c->basew = MAX(0, size.base_width);
		c->baseh = MAX(0, size.base_height);
	} else if (size.flags & PMinSize) {
		c->basew = MAX(0, size.min_width);
		c->baseh = MAX(0, size.min_height);
	} else
		c->basew = c->baseh = 0;
	if (size.flags & PResizeInc) {
		c->incw = MAX(0, size.width_inc);
		c->inch = MAX(0, size.height_inc);
	} else
		c->incw = c->inch = 0;
	if (size.flags & PMaxSize) {
		c->maxw = MAX(0, size.max_width);
		c->maxh = MAX(0, size.max_height);
	} else
		c->maxw = c->maxh = 0;
	if (size.flags & PMinSize) {
		c->minw = MAX(0, size.min_width);
		c->minh = MAX(0, size.min_height);
	} else if (size.flags & PBaseSize) {
		c->minw = MAX(0, size.base_width);
		c->minh = MAX(0, size.base_height);
	} else
		c->minw = c->minh = 0;
	if ((size.flags & PAspect) && size.min_aspect.x > 0 && size.max_aspect.y > 0) {
		c->mina = (float)size.min_aspect.y / size.min_aspect.x;
		c->maxa = (float)size.max_aspect.x / size.max_aspect.y;
	} else
		c->maxa = c->mina = 0.0;
	c->isfixed = (c->maxw && c->maxh && c->maxw == c->minw && c->maxh == c->minh);
	c->hintsvalid = 1;
}

void
updatetitle(Client *c)
{
	if (!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
		gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
	if (c->name[0] == '\0') /* hack to mark broken clients */
		strcpy(c->name, broken);
	publishstate();
}

void
updatewindowtype(Client *c)
{
	Atom state = getatomprop(c, netatom[NetWMState]);
	Atom wtype = getatomprop(c, netatom[NetWMWindowType]);

	if (state == netatom[NetWMFullscreen])
		setfullscreen(c, 1);
	if (wtype == netatom[NetWMWindowTypeDialog])
		c->isfloating = 1;
}

void
updatewmhints(Client *c)
{
	XWMHints *wmh;

	if ((wmh = XGetWMHints(dpy, c->win))) {
		if (c == selmon->sel && wmh->flags & XUrgencyHint) {
			wmh->flags &= ~XUrgencyHint;
			XSetWMHints(dpy, c->win, wmh);
		} else
			c->isurgent = (wmh->flags & XUrgencyHint) ? 1 : 0;
		if (wmh->flags & InputHint)
			c->neverfocus = !wmh->input;
		else
			c->neverfocus = 0;
		XFree(wmh);
	}
}

void
view(const Arg *arg)
{
	if ((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
		return;
	selmon->seltags ^= 1; /* toggle sel tagset */
	if (arg->ui & TAGMASK)
		selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
	focus(NULL);
	arrange(selmon);
}

Client *
wintoclient(Window w)
{
	Client *c;
	Monitor *m;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->win == w)
				return c;
	return NULL;
}

Monitor *
wintomon(Window w)
{
	int x, y;
	Client *c;

	if (w == root && getrootptr(&x, &y))
		return recttomon(x, y, 1, 1);
	if ((c = wintoclient(w)))
		return c->mon;
	return selmon;
}

/* There's no way to check accesses to destroyed windows, thus those cases are
 * ignored (especially on UnmapNotify's). Other types of errors call Xlibs
 * default error handler, which may call exit. */
int
xerror(Display *dpy, XErrorEvent *ee)
{
	if (ee->error_code == BadWindow
	|| (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch)
	|| (ee->request_code == X_PolyText8 && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolyFillRectangle && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolySegment && ee->error_code == BadDrawable)
	|| (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch)
	|| (ee->request_code == X_GrabButton && ee->error_code == BadAccess)
	|| (ee->request_code == X_GrabKey && ee->error_code == BadAccess)
	|| (ee->request_code == X_CopyArea && ee->error_code == BadDrawable))
		return 0;
	fprintf(stderr, "dwm: fatal error: request code=%d, error code=%d\n",
		ee->request_code, ee->error_code);
	return xerrorxlib(dpy, ee); /* may call exit */
}

int
xerrordummy(Display *dpy, XErrorEvent *ee)
{
	(void)dpy;
	(void)ee;
	return 0;
}

/* Startup Error handler to check if another window manager
 * is already running. */
int
xerrorstart(Display *dpy, XErrorEvent *ee)
{
	(void)dpy;
	(void)ee;
	die("dwm: another window manager is already running");
	return -1;
}

void
zoom(const Arg *arg)
{
	Client *c = selmon->sel;

	(void)arg;
	if (!selmon->lt[selmon->sellt]->arrange || !c || c->isfloating)
		return;
	if (c == nexttiled(selmon->clients) && !(c = nexttiled(c->next)))
		return;
	pop(c);
}

int
main(int argc, char *argv[])
{
	if (argc == 2 && !strcmp("-v", argv[1]))
		die("dwm-"VERSION);
	else if (argc != 1)
		die("usage: dwm [-v]");
	if (!setlocale(LC_CTYPE, "") || !XSupportsLocale())
		fputs("warning: no locale support\n", stderr);
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm: cannot open display");
	checkotherwm();
	setup();
	runautostart();
#ifdef __OpenBSD__
	if (pledge("stdio rpath proc exec", NULL) == -1)
		die("pledge");
#endif /* __OpenBSD__ */
	scan();
	run();
	if (restart) {
		XCloseDisplay(dpy);
		execvp(argv[0], argv);
		die("dwm: execvp '%s' failed:", argv[0]);
	}
	cleanup();
	XCloseDisplay(dpy);
	return EXIT_SUCCESS;
}

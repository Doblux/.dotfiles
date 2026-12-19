/* See LICENSE file for copyright and license details. */

/* appearance (runtime values, may be overridden by themes.toml) */
static unsigned int borderpx        = 1;        /* border pixel of windows */
static unsigned int snap            = 32;       /* snap pixel */
static unsigned int barheight       = 30;       /* fallback bar height; themes.toml may override */
static const char col_norm[]        = "#381420";
static const char col_sel[]         = "#FF0000";
static const char *colors[][1]      = {
	/*               border   */
	[SchemeNorm] = { col_norm },
	[SchemeSel]  = { col_sel  },
};

/* Quickshell bar theme fallbacks (themes.toml overrides at runtime) */
static const char *theme_background    = "#11090D";
static const char *theme_divider       = "#2E1722";
static const char *theme_text          = "#FFFFFF";
static const char *theme_muted         = "#FFFFFF";
static const char *theme_occupied      = "#FFE600";
static const char *theme_accent        = "#FF0000";
static const char *theme_accent_text   = "#11090D";
static const char *theme_font_family   = "OpenMono Nerd";
static const char *theme_font_fallback = "monospace";
static int theme_font_size             = 12;
static int theme_title_size            = 13;

/* tagging */
static const char *tags[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };

static const Rule defaultrules[] = {
	/* xprop(1):
	 *	WM_CLASS(STRING) = instance, class
	 *	WM_NAME(STRING) = title
	 */
	/* class      instance    title       tags mask     isfloating   monitor */
	{ "Gimp",     NULL,       NULL,       0,            1,           -1 },
	{ "firefox",  NULL,       NULL,       1 << 8,       0,           -1 },
};

/* layout(s) */
static const float mfact     = 0.55; /* factor of master area size [0.05..0.95] */
static const int nmaster     = 1;    /* number of clients in master area */
static const int resizehints = 1;    /* 1 means respect size hints in tiled resizals */
static const int lockfullscreen = 1; /* 1 will force focus on the fullscreen window */
static const int refreshrate = 60;  /* refresh rate (per second) for client move/resize */

static const Layout layouts[] = {
	/* arrange function */
	{ tile },        /* first entry is default */
	{ gaplessgrid }, /* gapless grid */
	{ bstack },      /* master row on top, stack row below */
	{ NULL },        /* no layout function means floating behavior */
};
/* names used by setlayout in hotkeys.toml; keep in sync with layouts[] */
static const char *layoutnames[] = { "tile", "gaplessgrid", "bstack", "floating" };

/* TOML configuration directory, relative to $HOME */
static const char configdir[] = "/Documentos/GitHub/.dotfiles/config";

/* key definitions */
#define MODKEY Mod4Mask

/* commands */
static const char *termcmd[]  = { "kitty", NULL };

/*
 * Minimal fallback, used only when config/hotkeys.toml is missing, empty
 * or has no valid entries. The full keymap lives in that TOML file.
 */
static const Key defaultkeys[] = {
	{ MODKEY,                       XK_Return, spawn,          {.v = termcmd } }, /* terminal */
	{ MODKEY|ShiftMask,             XK_q,      quit,           {0} }, /* quit */
	{ MODKEY|ControlMask|ShiftMask, XK_q,      quit,           {.i = 1 } }, /* restart */
};

/* button definitions */
static const Button buttons[] = {
	/* click                event mask      button          function        argument */
	{ ClkClientWin,         MODKEY,         Button1,        movemouse,      {0} },
	{ ClkClientWin,         MODKEY,         Button2,        togglefloating, {0} },
	{ ClkClientWin,         MODKEY,         Button3,        resizemouse,    {0} },
};


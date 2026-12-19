#!/bin/sh
WALLPAPER="$HOME/Documentos/GitHub/.dotfiles/Wallpapers/wallpaper.png"

[ -f "$WALLPAPER" ] && feh --bg-fill "$WALLPAPER"

/usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 &
# dwm reserves the top barheight itself; Quickshell only draws the bar.
if command -v quickshell >/dev/null 2>&1; then
	QT_QPA_PLATFORM=xcb quickshell -n -d -p "$HOME/Documentos/GitHub/.dotfiles/config/quickshell" >/dev/null 2>&1 &
fi
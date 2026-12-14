#!/bin/sh
WALLPAPER="$HOME/Documentos/GitHub/.dotfiles/Wallpapers/wallpaper.png"

[ -f "$WALLPAPER" ] && feh --bg-fill "$WALLPAPER"

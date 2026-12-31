# Changelog

What changed for the people who use Caki, newest version first. Changes that are not
released yet are under "Unreleased".

## 0.3.1 – 2026-12-31

- Opening the settings no longer makes a maximized window small
- The settings show the colors chosen for the code when the interface changes between light and dark

## 0.3.0 – 2026-12-31

- The application is now `io.github.sabriunal.Caki`, with a capital C. The one installed before,
  `io.github.sabriunal.caki`, gets no more updates: install Caki again from its page. The
  settings start anew
- The choice between light and dark is only in the menu, and no longer in the settings too
- Choose the font of the text and its size
- Wrap long lines, choose the width of tabs, and hide the line numbers
- Choose the colors of the code apart from the color theme, or no colors
- Start with the tool used last, or always with the same one
- Reset the settings, also with the options of the tools
- The tabs of the settings stay above them when the window gets larger

## 0.2.2 – 2026-12-29

- Settings and About are in a menu at the top right, which also changes between light and dark
- The settings have tabs for the dark and the light themes, and Light and Dark bring back the
  theme of this kind that was chosen last
- The language can be chosen in the settings
- The menu has a list of all keyboard shortcuts (Ctrl+F1)
- Some tooltips and menus were in English, whatever the language; and a tooltip had a number in
  place of the keys
- After an update, Caki no longer uses parts of the version before, with which it could fail
  to start

## 0.2.1 – 2026-12-24

- JSON ↔ YAML, Sort MetaInfo and NuGet Sources are together in the category Flatpak, which is
  the first one now
- The icon of NuGet Sources has the color of the other icons in the sidebar
- 13 more color themes, so that Caki has all those of Kate: ayu Dark, Light and Mirage,
  Catppuccin Frappé and Macchiato, Falcon, Homunculus, Oblivion, Printing, Radical,
  Tokyo Night Storm, Vim Dark and VSCodium Dark

## 0.2.0 – 2026-12-24

- New tool: File Checksums computes the SHA-256, SHA-512, SHA-1 or MD5 hash of any number of
  files, and of files behind a URL. Caki therefore has access to the network now.
  The list is still there after closing and opening Caki
- New tool: NuGet Sources makes the sources of a Flatpak manifest from the names of NuGet
  packages
- New tool: Sort MetaInfo sorts the tags of an AppStream metainfo file by importance, turns
  old formats such as AppData into the current one, breaks long lines, removes empty
  release notes and tells which required tags are missing
- Files can be dropped into Caki from a file manager; the Flatpak could not find them
- The About page and the software center link to the new web page

## 0.1.0 – 2026-12-24

The first version.

- Convert between JSON and YAML, including Flatpak manifests with comments
- Format JSON and XML without altering numbers, key order or mixed content
- Validate JSON and XML, optionally against XSD, RELAX NG or DTD schemas
- Beautify and minify JavaScript and CSS
- Light and dark color themes such as Dracula, Nord and Solarized, or the colors of the desktop
- English and Turkish

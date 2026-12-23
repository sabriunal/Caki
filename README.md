# Caki

<img src="data/icons/hicolor/scalable/apps/io.github.sabriunal.caki.svg" width="128" align="right" alt="A red pocket knife with its tools unfolded">

A Kirigami toolbox for developers. The name comes from *Çakı*, Turkish for
pocket knife, and in Turkish the application is called Çakı.

**[sabriunal.github.io/Caki](https://sabriunal.github.io/Caki/)** has more screenshots and
the installation.

<picture>
  <source srcset="data/screenshots/dark.png" media="(prefers-color-scheme: dark)">
  <img src="data/screenshots/light.png" alt="Caki after converting a Flatpak manifest from JSON to YAML">
</picture>

## Contributing

Please open a request in the [issue tracker](https://github.com/sabriunal/Caki/issues).

## Made with AI

This application was written with [Claude Code](https://claude.com/claude-code),
Anthropic's coding agent, using the Claude Opus 5.6 model. Sabri Ünal decided what it
should do and how it should look, and gave feedback on each version.

## License

GPL-3.0-or-later. The JSON → YAML conversion is based on
[flatpak-json2yaml](https://github.com/flatpak/flatpak-builder-tools/tree/master/flatpak-json2yaml)
(MIT, Christoph Reiter), and the way it writes strings on
[PyYAML](https://pyyaml.org) (MIT). [js-beautify](https://beautifier.io) (MIT) indents
JavaScript and CSS and is included in the source.

<h1>ELF file viewer </h1>

<b>Requires:</b>
```
libelf
ncurses-devel
```

<b>How to build (example for the `release` preset):</b>
```
cmake --preset release
cmake --build --preset release
```

Note: the following commands print the available presets:
```
cmake --list-presets
cmake --build --list-presets
```

<b>Usage:</b>
```
./elfibia elf-file
```
```
F1 or ? shows the help window
```

<b>Gallery:</b>
<p>
  <a href="./docs/img/elf-header.png"><img src="./docs/img/elf-header.png" width="30%" alt="ELF header view" /></a>
  <a href="./docs/img/elf-segments.png"><img src="./docs/img/elf-segments.png" width="30%" alt="Segments view" /></a>
  <a href="./docs/img/elf-sections.png"><img src="./docs/img/elf-sections.png" width="30%" alt="Sections Summary view" /></a>
  <a href="./docs/img/dynamic-section.png"><img src="./docs/img/dynamic-section.png" width="30%" alt="Dynamic section view" /></a>
  <a href="./docs/img/dynstr-strtab.png"><img src="./docs/img/dynstr-strtab.png" width="30%" alt="Dynamic STRTAB view" /></a>
  <a href="./docs/img/text-section.png"><img src="./docs/img/text-section.png" width="30%" alt="Text section view" /></a>
</p>

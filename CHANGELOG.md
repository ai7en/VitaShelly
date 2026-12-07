# VitaShelly 2.48

- Settings are split into three pages: Interface (theme, accent, opacity, blur, acrylic, flat background, font size, selection color, cover preview, dual pane), General and System (language, power). L / R switch the page, a tab strip and a hint line are shown
- Context menu and the More submenu scroll when there are more rows than fit on the screen; the last entries are no longer cut off
- Dual pane can be switched on and off with Left + Up (also in Settings > Interface); the opening of the second pane is written to the log

# VitaShelly 2.47

- Hotkey reminder: a small panel with the Left-button shortcuts (new tab, switch tab, close tab, switch pane, bookmarks, recent files, QR) pops up when Left is held for about half a second. A full list of controls is in More > Hotkeys

# VitaShelly 2.46

- Tabs (up to 6): hold Left and press Cross for a new tab (opens at the current folder), L / R to switch, Start to close. The tab bar is shown in the footer when there is more than one tab. Each tab keeps its own folder and position (marks are kept too); switching is not possible inside an archive
- Dual pane (Settings > "Dual pane (second tab beside)", off by default): shows the active tab and a second tab side by side. Left + Select switches the active pane, so you can copy in one pane and paste in the other. The image preview and touch navigation are turned off while two panes are shown; the setting can be switched off at any time

# VitaShelly 2.45

- New style options in Settings: panel opacity now has 5 levels (Clear, Transparent, Normal, Dense, Solid), "Background blur" (Sharp, Soft, Very soft) and "Acrylic grain" (Off, Light, Strong: fine grain and a soft light on glass panels)
- 6 new themes: Ocean, Amethyst, Crimson, Mocha (dark), Mint and Lavender (light)
- 6 new accent colors: Amber, Lime, Cyan, Magenta, Coral, Teal
- The opacity setting is stored under a new key (GLASS_LEVEL), so it is reset to Normal once

# VitaShelly 2.44

- Plugin editor: SELECT opens backups. Triangle makes a backup of config.txt and every plugin file listed in it (ux0:VitaShelly/backups/tai-<date>), Cross restores one (press twice, files go back to their original paths), Square deletes one (press twice)
- More > "Activity history": what the queue (compress, copy, move, extract, convert), the web page (upload, download, delete, rename, new folder) and the plugin editor did, with time and result. Stored in ux0:VitaShelly/history.txt
- More > "Send file via QR" (on a file): serves only that one file at a secret address and shows a QR code; scan it with a phone and the file downloads. Nothing else is reachable in this mode

# VitaShelly 2.43

- ZIP/7z compression and Copy/Move (plain copies and moves between partitions) now run in the background queue: start several jobs, keep browsing, progress capsule in the header, L+R+SELECT cancels. A cancelled or failed archive is removed instead of left half-written
- Web transfer: delete, rename and new folder from the browser page (with confirmation), thumbnails for images and LiveArea icons for VPK/ZIP/PBP files
- More > "Plugin editor (taiHEN)": edit ur0:tai/config.txt (falls back to ux0:tai/config.txt). Cross enables/disables a plugin (comments the line out), Square removes it (press twice), L/R moves it, Triangle adds a plugin file found in ur0:tai / ux0:tai, START saves. Shows "file missing" and "wrong section?" (kernel module outside *KERNEL). The previous file is kept as config.txt.bak

# VitaShelly 2.42

- More > "Web transfer (Wi-Fi)": starts a small HTTP server (port 8080) so you can browse ux0:/uma0:/imc0:/xmc0:, download and upload files from a browser on the same Wi-Fi (drag and drop, progress bars). The address contains a random secret token; a QR code of the address is shown on screen. Circle stops the server. Plain HTTP, local network only
- Uploads are written to a .part file and renamed when complete, so an interrupted transfer never leaves a half-written file under the real name

# VitaShelly 2.41

- Info card for disc images (.iso, .cso, raw .bin/.img): volume label, platform (PSP/PS1), title, game ID, region, version, firmware, PSP icon; CSO shows the compression ratio
- More > "Smart collections": Recent files, Large files, Images, Disc images and PBP, Packages and archives, Music and video, collected across ux0: (system folders skipped). Cross jumps to the folder with the file focused

# VitaShelly 2.40

- More > "Space usage of this folder": sizes of everything in the folder as sorted bars, Cross drills into a folder, Circle goes back
- More > "Find duplicate files here": scans the tree, groups identical files (full SHA-1 up to 8 MB, size + 3 sampled blocks for bigger ones), mark copies and delete them; at least one copy of each group always stays

# VitaShelly 2.39

- Info cards on the right: game folders (also PSP/PS1 folders with EBOOT.PBP), VPK and PBP packages (title, ID, version, type, file count), .sfo files, ZIP archives (file count, unpacked size, top-level names) and text files (first lines)

# VitaShelly 2.38

- Image preview window is translucent glass again (the opaque backing from 2.37 is reverted)

# VitaShelly 2.37

- Image preview window has an opaque backing, the list columns no longer show through its text

# VitaShelly 2.36

- Image preview window is about 1.4x larger (420x368, picture area 396x240)

# VitaShelly 2.35

- Preview: textures are released a few frames after their last use (the GPU could still be drawing them), stricter PNG size checks (<=4096x4096), image loads are logged to log.txt

# VitaShelly 2.34

- Fix freeze when moving the cursor over .vpk files: the preview read the whole package like a stream. The icon is now read directly from the ZIP directory (a few seeks)

# VitaShelly 2.33

- Image preview window on the right for JPEG/PNG/BMP: scaled picture, resolution, size, date. Large JPEGs are decoded scaled down. D-pad Right hides/shows it
- Fix: results and errors of background jobs were only picked up while a dialog was open

# VitaShelly 2.32

- Log file ux0:VitaShelly/log.txt (rotated at 200 KB): errors, queue jobs, update check details, self-install steps
- Find by name: Triangle > "Find by name" jumps to the next entry containing the text (repeat to find the next one)

# VitaShelly 2.31

- Background queue: CSO/CHD conversions and "Extract all" run in a worker thread, several can be queued, you keep browsing. Progress capsule in the header; cancel everything with L+R+SELECT
- Settings: panel opacity (Transparent/Normal/Dense), flat background switch, "About VitaShelly" (version, build time, title ID)
- The header shows the full version (2.30 was printed as 2.3)

# VitaShelly 2.30

- More > "Extract all here": unpacks any archive in the background with progress and cancel, without listing it first (for huge solid RAR/7z)
- Archive listing that takes too long now explains what to do
- CSO/CHD conversions work on all marked files at once, with one progress bar
- Cover preview: icon0 of the focused game folder or .vpk (setting "Show cover preview")
- Readable hints for common errors (no space, access denied, installer rejected package, ...)

# VitaShelly 2.29

- "Create LiveArea bubble" for PSP/PS1 game folders in ux0:pspemu/PSP/GAME (needs NoPspEmuDrm). Takes PARAM.SFO/ICON0 from EBOOT.PBP if sce_sys is missing, then promotes the folder

# VitaShelly 2.28

- Pack to .7z: choose "Compress" and change the archive name extension from .zip to .7z (LZMA2, levels follow the compression setting, capped at 6 for RAM)

# VitaShelly 2.27

- Opening a huge solid RAR no longer freezes the app: listing gives up after 20 seconds with an error instead

# VitaShelly 2.26

- Installing a VitaShelly .vpk from the file browser now goes through the updater app (fixes error 0x80101114)
- Update check shows why it failed (curl error, HTTP code, reply size) instead of "no updates"

# VitaShelly 2.25

- Five more UI styles: Midnight (near-black), Graphite (neutral dark), Forest (dark green), Sunset (dark magenta), Sakura (light pink)

# VitaShelly 2.24

- Free space bar follows the accent palette (turns red below 5% free)

# VitaShelly 2.23

- Settings: accent palette (folders, archives, images, focus) with 6 palettes: Ice, Violet, Mint, Rose, Azure + Gold, Mono

# VitaShelly 2.22

- Settings: compression level for CSO/CHD (Fast / Normal / Maximum)

# VitaShelly 2.21

- Compress to CHD: More -> "Compress to CHD" on .cue (with its .bin files) and .iso files (CHD v5, zlib)

# VitaShelly 2.20

- CHD -> BIN/CUE: More -> "Extract CHD to BIN/CUE" on .chd files (CD images, PS1 and others), based on libchdr

# VitaShelly 2.19

- ISO <-> CSO conversion: More -> "Compress to CSO" on .iso files and "Decompress CSO" on .cso files
- Update errors now report the failing step (HTTP code or installer error) instead of failing silently

# VitaShelly 2.18

- Custom app icon, LiveArea background and start image
- Splash screen on launch (hold L to skip)

# VitaShelly (based on VitaShell 2.16)

- New glass interface: rounded translucent panels, blurred background, rounded icons, battery and progress bars
- Three styles: Aurora, Frost, Ember (Settings -> Theme)
- Removed Default/Electron themes and external theme loading
- Own title ID (VITASHLY0) and data folder (ux0:VitaShelly/), can be installed next to VitaShell
- In-app update from this repository (Settings -> Check for updates, optional auto check); updater has its own title ID

# VitaShell 2.15 (mod by theheroGAC)

## What's New in 2.15

### Settings & Configuration Changes
- **DISABLED Automatic Updates**: Automatic update checks disabled by default for faster startup
- **Battery Info Relocation**: Moved Battery Information from Power Settings to Main Settings menu
- **Audio Repeat Mode**: Added complete audio repeat functionality with 3 options (None/Repeat One/Repeat All)
- **Enhanced Settings Menu**: Reorganized settings layout for better user experience

### Menu Structure Updates
- **Main Settings Menu**: Added Battery Info and Audio Repeat Mode options
- **Power Settings Menu**: Streamlined to core power functions (Reboot/Power Off/Standby)
- **Improved Navigation**: Better organized settings with logical grouping

### Localization Updates
- **Italian Language Enhancement**: Updated both resources/italian.txt and l10n/italian.txt
- **New Translation Strings**: Added translations for all new settings options
- **Complete Localization**: Full Italian support for all new features

### Technical Improvements
- **Faster Startup**: Disabled automatic network update checks for improved boot time
- **Manual Updates**: Users can still check for updates manually via "Check Updates" option
- **Configuration Persistence**: All new settings properly saved and restored
- **Memory Optimization**: Efficient settings handling and menu navigation
- **Language Restart Fix**: Fixed inverted button logic for language change restart confirmation
- **Smart Scrolling**: Added automatic scrolling that follows navigation for better UX
- **Initial fix for QR code scanner by Isage (RealYoti#8) and then further improvements implemented in the code

---

### Credits & Acknowledgments

- **Original Author**: TheFloW - Creator of VitaShell
- **Core Contributors**: isage and TheRealYoti - Major code and feature contributions
- **Mod Developer**: theheroGAC - Multilingual implementation and enhancements (active development since v2.06, continuously adding new features and fixing issues)
- **Version 2.15 Modifications**:
  - Disabled automatic updates for faster startup
  - Relocated Battery Info to Main Settings menu
  - Added complete Audio Repeat Mode functionality
  - Enhanced Italian language localization
- **Performance Optimization**: Advanced QR scanner optimizations and threading improvements
- **French Translation**: chronoss09 - Complete French localization
- **Japanese Translation**: yyoossk - Enhanced Japanese translation updates
- **Italian Translation**: Enhanced Italian localization for new features
- **Theme Development**: Electron theme improvements and compatibility updates
- **Community**: Beta testers and language contributors
- **Open Source**: Thanks to all contributors and the VitaSDK team
--

This custom build focuses on user experience improvements with faster startup times, better organized settings menus, complete audio repeat functionality, and enhanced localization support!

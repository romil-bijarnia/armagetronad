# config/ Directory

## Summary
Configuration files for game settings, server defaults, and user preferences.

## Details

The config directory contains all configuration files used by Armagetron Advanced. These files define default settings, user preferences, server configurations, and other runtime parameters. The configuration system supports hierarchical loading, allowing system-wide defaults to be overridden by user-specific configurations.

Key files include: `settings.cfg` which contains the default client settings including display options, input bindings, network preferences, and gameplay parameters; `settings_dedicated.cfg` which provides defaults specifically for dedicated server operation; `settings_visual.cfg` for graphics and rendering settings; `settings_authentication.cfg` for authentication-related configuration; `rc.config` for runtime configuration that can be modified during game execution; `aiplayers.cfg` for AI opponent configurations; and `languages.txt` which indexes available language files.

The configuration files use a custom format with `SETTING_NAME value` syntax, supporting comments with `#` and file inclusion with `SINCLUDE filename.cfg`. Settings can be accessed and modified both from configuration files and from the command line.

## Directory Structure

```
.
├── Makefile.am           # Build configuration for config files
├── aiplayers.cfg         # AI player configurations
├── rc.config             # Runtime configuration
├── settings.cfg          # Default client settings
├── settings_authentication.cfg  # Authentication settings
├── settings_dedicated.cfg      # Dedicated server settings
├── settings_visual.cfg   # Visual/graphics settings
└── languages.txt         # Language index
```

## Technologies

- **Format**: Custom text-based configuration format
- **Parsing**: `tConfiguration` class in src/tools/
- **Inclusion**: Hierarchical with `SINCLUDE` directive

## Coding Conventions

- **Setting Format**: `SETTING_NAME value` or `SETTING_NAME value # comment`
- **Inclusion**: `SINCLUDE filename.cfg` to include other config files
- **Comments**: Lines starting with `#` are ignored
- **Overrides**: Later definitions override earlier ones

## Key Patterns

- Hierarchical configuration pattern
- Configuration override pattern
- File inclusion pattern

## Build System

- Configuration files are installed to `${sysconfdir}` (typically /etc/armagetronad/ or similar)
- `config_DATA` in Makefile.am lists files to install
- System-wide defaults can be overridden with `--enable-automakedefaults` or similar options
- Supports per-user configuration in `~/.armagetronad/` or similar

## Graphics profiles

`graphics_classic.cfg` and `graphics_legacy.cfg` contain appearance defaults for the Display Settings selector. Keep resolution, frame limits, anti-aliasing and gameplay settings out of these presets. `GRAPHICS_PREF_*` entries persist appearance values that resource-pack settings otherwise do not save. They restore before autoexec, not after it. Older startup presets should use `GRAPHICS_STYLE_DEFAULT` to avoid replacing an explicit menu choice.

Legacy defaults to Smooth, which keeps the original Custom view geometry and turn response. Chase is opt-in. The Custom camera inherits `CAMERA_CUSTOM_MOTION` from the preset. Each `CUSTOM_CAMERA_MOTION_1` through `CUSTOM_CAMERA_MOTION_4` setting accepts -1 (inherit), 0 (Standard), 1 (Smooth) or 2 (Chase).

Both presets start with floor reflections off. The Display Settings switch enables reflections of objects and walls on polished glass. Zero softness avoids the extra copy and blur. A positive saved softness still selects the filtered path. Keep the glow threshold above the floor seams so the brighter rim lights and trails remain distinct. Saved appearance choices still take precedence.

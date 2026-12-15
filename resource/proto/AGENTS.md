# resource/proto/ Directory

## Summary
Prototype resource files and definitions for Armagetron Advanced.

## Details

The proto directory contains prototype resource files including textures, models, sounds, and other assets in their source/definition format. These files are processed and installed to the final resource locations. The directory is organized by contributor or content type, with each subdirectory containing resources from a specific author or for a specific purpose.

## Directory Structure

```
.
├── AATeam/              # Resources from AATeam
├── Anonymous/           # Anonymous contributor resources
│   ├── original/        # Original resource files
│   ├── polygon/         # Polygon-based resources
│   │   └── regular/     # Regular polygon resources
│   └── shapes/          # Various shape resources
├── Luke-Jr/             # Resources from Luke-Jr
│   └── n-gon/           # N-gon polygon resources
├── Your_mom/            # Resources from Your_mom
│   ├── inaktek/         # Inaktek resources
│   └── repeat/          # Repeating pattern resources
└── Z-Man/              # Resources from Z-Man
    └── fortress/         # Fortress-related resources
```

## Technologies

- **Formats**: Various image, model, and sound formats
- **Processing**: Resource compilation and optimization

## Key Patterns

- Contributor-organized resource structure
- Prototype to production resource pipeline
- Resource categorization by type and author

## Optional Legacy cockpit

`Romil/blacklight.aacockpit.xml` supplies the compact HUD selected by the Legacy profile. Classic selects the existing Anonymous standard cockpit. Use `preserveAspect="true"` on label faces to render text at the intended pixel height.

Keep the score and three instruments in the lower left, with the team counts, map, ping and optional frame rate in the lower right. Both backgrounds fade out before the centre to leave the trail visible. The rubber reading shows usage against the server limit. Amber indicates exhausted rubber or a brake reserve of 20% or less.

Keep the frame rate and its unit under matching `SHOW_FPS` conditions. The numeric operand goes on the left because it provides the comparison operator. Check both a 16:9 replay and a 4:3 replay when adjusting spacing.

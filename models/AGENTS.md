# models/ Directory

## Summary

3D model definitions and resources for Armagetron Advanced's rendering system.

## Details

This directory contains 3D model files and definitions used for rendering various game objects and elements in Armagetron Advanced. These models define the geometry, textures, and rendering properties of 3D objects in the game world.

The model system allows for complex 3D visual elements beyond the basic game geometry, enhancing the visual richness of the game experience.

## Directory Structure

```
. (3D model files, typically with .mod extension or other model formats)
```

## Technologies

- **Model Formats**: Custom .mod format or other 3D model formats
- **Rendering**: OpenGL-based rendering of 3D models
- **Dependencies**: Rendering system in src/render/

## Integration

- **Resource System**: Model files loaded and managed by the resource management system
- **Rendering Layer**: Used by the rendering system for 3D model rendering
- **Game Objects**: Associated with specific game objects and entities
- **Configuration**: Model usage and properties configurable through game settings

## Key Features

- **3D Geometry**: Complex 3D shapes and structures
- **Texturing**: Support for textured 3D models
- **Lighting**: Integration with the game's lighting system
- **Animation**: Support for animated 3D models
- **Performance**: Optimized for real-time rendering performance

## Model Types

- **Game Objects**: 3D models for game entities and objects
- **Environment**: Environmental models for game arenas and backgrounds
- **UI Elements**: 3D UI elements and decorative objects
- **Effects**: 3D elements for visual effects and animations

## Usage

- **Visual Enhancement**: Rich 3D visuals for game elements
- **Customization**: Custom 3D models for game modification
- **Theming**: Model variations for different visual themes
- **Performance**: Efficient rendering of complex 3D geometry

## File Formats

- **Custom Format**: .mod files for Armagetron-specific model definitions
- **Standard Formats**: May support standard 3D model formats
- **Conversion**: Tools for converting between different model formats

## Authored Legacy model

`lightcycle-authored.bin` is a bounded LCMESH1 export with separate wheel groups and optical coverage. Retain `lightcycle-CREDITS.txt` and `lightcycle-LICENSE.txt` when distributing it. Editable Blender sources and the exporter are in `art/lightcycle-authored/`. Code remains GPL; the authored model is CC BY 3.0.

Run the Blender export with `rider.py` and `export_lods.py` beside the exporter. Group 3 stores the helmet surface tag, distance to trim, lateral travel and roll in the four optical coordinates. The tag is −1 on glass, +1 on the helmet shell, brow and fittings, and zero on the rest of the rider. Preserve both edges of the brow in every detail level. Regenerate every detail variant after changing the rider so contacts and seams remain aligned.

Run `art/lightcycle-authored/export_lods.py` with NumPy and meshoptimizer 0.2.30a0 to rebuild `lightcycle-sport.bin`, `lightcycle-race.bin` and `lightcycle-distant.bin` from the authored mesh. Keep the axle centres and nonempty material slots identical. Each tyre, rim and hub shares its edge samples across the adjacent surfaces. On wheel groups only, optical Z stores a constant finish per triangle. The IDs are 0 for the light guide, 1 for the satin bore, 2 for titanium, 3 for carbon, 4 for tread and 5 for the inner seat. Regenerate the rear profile and both axle heights with the full model. Package all four models with the original credit and licence.

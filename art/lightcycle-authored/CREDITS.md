# Source credit

**Tron Lightcycle — LiNk2.0**

Source: https://blendswap.com/blend/4098

Released under **Creative Commons Attribution 3.0**. The license supplied with
the download is preserved verbatim in `source/BLENDSWAP_LICENSE.txt`.
License terms: https://creativecommons.org/licenses/by/3.0/

The source author credits **masterxeon1001** for the base human mesh on the
model's BlendSwap page.

The original download is preserved as `source/original.blend`. The working
copy converts the legacy Blender Internal materials to current node materials,
binds the existing UVs and packed textures, shares the light colour between the
cycle and rider, and adds review lighting, cameras and a static trail study.
The authored bike and rider mesh coordinates, topology and posing rig are
preserved underneath the requested single-level smoothing modifiers. Structural
crease and shallow normal-seam settings were adjusted for that pass. These
conversion and smoothing changes are not part of the original download.

The October 23 finish revision repairs light-mask seams and the helmet contour,
uses black non-emissive base materials, shortens the upper rear shell to clear
the identity disc, and replaces the raised rear fin with a flush optical stripe.
The game derivative evaluates the bike mesh and lowers the rear fairing.
The original rider and suit mask remain in the Blender workflow. The current
game export uses a new rider built by rider.py with fitted armour, geometric
light strips, visor and bank weights. The renderer applies each player's colour.
The original model, rather than these changes, is credited to LiNk2.0.

The later colour correction preserves saturated optical colours in both the
Blender review and the native renderer. It does not change the source authorship.

The game models adapt the racing crouch, visor, disc and illuminated seams
from the Blender review. All four versions revolve the tyre, lens and inner
barrel around each game axle. The exporter stores the surface finish on each
wheel triangle and fits the lightwall profile to the new rear silhouette.

Retain these source credits and the supplied license with any redistributed
asset or derivative.

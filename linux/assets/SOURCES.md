# Native Linux UI assets

Manrope regular and bold are from the user-supplied V4 design bundle. The accompanying SIL Open Font License is in fonts/manrope/OFL.txt. Japanese text uses the Noto CJK fonts installed by the Linux package. The native UI does not use rendered mock screenshots or web layouts as assets.

The artwork in tests/visual/synthetic-art.jpg is a reduced JPEG of the user-supplied synthetic Gallery artwork. It is used only by native screenshot fixtures.

The native map uses Natural Earth 1:110m land geometry. Natural Earth dedicates this dataset to the public domain. Coordinates are drawn with an equirectangular projection. Day–night shading uses the synchronized UTC clock and an approximate solar declination and equation of time.

The generated evening panorama, satellite image and artwork aspect variants under `linux/tests/visual` come from the user-supplied design material. They are fixture assets for native visual tests. The satellite image is synthetic and the evening panorama is an illustration.

- [Natural Earth land geometry](https://github.com/nvkelso/natural-earth-vector/blob/master/geojson/ne_110m_land.geojson)
- [Natural Earth terms of use](https://www.naturalearthdata.com/about/terms-of-use/)

Country markers use the representative points of the existing Natural Earth Admin 0 export.
The disaster map is a simplified display of the Japan Meteorological Agency GIS for weather
warnings, earthquake regions and tsunami forecast areas. The source archive hashes are in
`firmware/pixovue/DisasterMapData.hpp`. Run `python3 tools/generate-linux-jma.py` to regenerate
the display geometry. Alert targeting uses provider codes. The simplified paths are for drawing only.

- [気象庁 地理情報データ](https://www.data.jma.go.jp/developer/gis.html)

The lunar phase illustration uses NASA Scientific Visualization Studio's [CGI Moon Kit](https://science.nasa.gov/svs/cgi-moon-kit/)
assets `lroc_color_2k.jpg` and `ldem_3_8bit.jpg`. The color map is adapted from the LRO Camera
Lunar Reconnaissance Orbiter Wide Angle Camera (LROC WAC) natural-color mosaic; the elevation map
uses Lunar Orbiter Laser Altimeter (LOLA) data. NASA SVS credits the visualization to Ernie Wright
(USRA) and the science to Noah Petro (NASA/GSFC). The maps are projected onto a sphere and shaded
locally for the displayed lunar phase.

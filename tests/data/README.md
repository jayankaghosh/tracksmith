# Test data

## face.jpg

Neil Armstrong's official NASA portrait (1969, NASA photo S69-31741), cropped to 16:9 and scaled to
640x360. Public domain: a work of the US federal government (NASA).

- Source: https://commons.wikimedia.org/wiki/File:Neil_Armstrong_pose.jpg
- Original: https://www.nasa.gov/images/content/464436main_S69-31741_full.jpg
- Made with: `ffmpeg -i Neil_Armstrong_pose.jpg (960 px wide copy) -vf "crop=960:540:0:60,scale=640:360:flags=area" -q:v 3 face.jpg`

The face's centre (394.7, 175.4) and box height (135.6 px) in `tests/FaceFinderTests.cpp` are what
OpenCV's YuNet finds in this file.

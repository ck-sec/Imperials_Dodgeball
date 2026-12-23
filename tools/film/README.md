# Homepage film

`video/imperials-intro.mp4` and `.webm` are rendered from the C++ in this folder. There is no stock footage and no
video editor project: change the code and run `./make.sh <working folder>` to get a new film.

| File | What it does |
| --- | --- |
| `rush.cpp` | Path tracer: hall, floor, foam balls, strip lights, depth of field, motion blur, denoising, colour grade |
| `film.inc` | The edit: four shots, camera moves, light cues and the foam ball simulation for the hit |
| `art.js` | Lettering on the floor and wall, and the print on the balls, drawn from the club logo and font |
| `sound.py` | Soundtrack: light tubes, air, impacts and hall echo, all synthesised |
| `make.sh` | Runs everything and writes the files the site uses |

The film is 13.6 seconds at 24 frames per second and loops from black to black.

Useful while editing:

```
./rush still 190 test.ppm --w 960 --h 540 --spp 8     # one frame, quickly
./rush frames 0 325 low --w 640 --h 360 --spp 4       # a rough version of the whole film
./rush cues cues.txt                                  # times of the impacts, for the sound
```

The denoiser is [Open Image Denoise](https://www.openimagedenoise.org) (Apache 2.0), taken from the `pyoidn` package.

# Source Engine - Black Mesa for macOS

This is a native macOS port of [Black Mesa](https://store.steampowered.com/app/362890/Black_Mesa/): a decomp of Black Mesa built off the TF2 2018 Source Engine leak and `nillerusr`'s build system. It runs the Black Mesa you own on Steam.

## Building & Installing

Clone the repository with its submodules and run every command below from inside it:

```sh
git clone --recursive --branch public-beta https://github.com/Yash-Singh1/bms_osx.git
cd bms_osx
```

Install the Xcode Command Line Tools (`xcode-select --install`), then the dependencies with [Homebrew](https://brew.sh):

```sh
brew install python3 sdl2 sdl2_mixer freetype fontconfig curl openssl@3 libogg libvorbis libpng qt@5
```

Black Mesa has no Mac version on Steam, so Steam starts this port as a Steam Play tool. Install [NotProton](https://github.com/NotProtonNot/NotProton), which turns Steam Play on in Steam for Mac.

Then build and install:

```sh
python3 ./waf configure -T release --prefix='' --build-games=bms
python3 ./waf build
python3 ./waf install --destdir="$HOME/Library/Application Support/Steam/compatibilitytools.d/blackmesa_native"
```

Quit Steam and start it again with NotProton, once, so Steam finds the tool. Then, in Steam:

1. Right-click **Black Mesa** and open **Properties > Compatibility**.
2. Tick **Force the use of a specific Steam Play compatibility tool** and choose **Black Mesa (native macOS)**.
3. Install Black Mesa. Steam downloads the Windows version, whose game files this port uses.

## Launching

Press **Play** in Steam. Each launch copies the installed build into the Black Mesa folder first, so after rebuilding, run `waf install` again and press **Play**.

Apple silicon and Intel Macs both build the same way. The game uses Metal on macOS 11 or later and OpenGL on older systems. To switch, choose **Options > Video > Renderer**, or add `-gl` or `-metal` to the launch options.

## December public beta

To use the [December update](https://store.steampowered.com/news/app/362890/view/705539805249798712), select `public-beta` in Black Mesa's Steam properties and let Steam finish updating. Steam supplies the new maps, fonts, menu pages and shaders.

If you already cloned the port, run `git fetch origin` and `git switch public-beta` in your checkout. Then repeat the build and install commands above.

The beta menu adds caption size under Audio and switches for model occlusion and parallax occlusion mapping under Video. On the stable branch, the existing menus still work. You can change caption size in the console with `cc_fontscale` (default `1`, range `0.75` to `1.5`).

Keep a save from before Surface Tension and Gonarch's Lair. Crowbar warns that saves made on the changed maps may fail to load.

## Blue Shift

Subscribe to [Black Mesa: Blue Shift](https://steamcommunity.com/sharedfiles/filedetails/?id=2424633574) in the Steam Workshop and wait for the download. In Black Mesa, choose **Add-ons > Games > Black Mesa: Blue Shift > Switch Game**, or set the Steam launch options to `-game bshift`.

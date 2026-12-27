# segy
This filter draws the traces of SEG-Y seismic files as one picture, with a time scale: all the traces side by side, or the middle section of a volume. What goes both ways is drawn from blue to red, and what does not (speeds) from violet to yellow.

| Read | Not read |
|---|---|
| revisions 0 to 2.1 (`.sgy`, `.segy`), high byte first or low byte first; IBM and IEEE floats, whole numbers of 8 to 64 bits; traces of different lengths, more text headers, more trace headers | fixed point with gain (format 4), SEG-D, SU |

A file whose traces are numbered by inline and crossline is a volume: its middle section is
drawn, and named above the picture. The colours span 99 % of the samples; what a trace does not
have is grey. Above 1400 traces, one out of a few is drawn.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute segy_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.

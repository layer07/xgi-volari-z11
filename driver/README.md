# The driver

This is `drivers/gpu/drm/xgi/` as it is in my kernel tree. `SOURCE` says
which commit. A script copies the files here, so don't send patches
against this folder. Patches go to the list.

## Building it without a kernel tree

You need the headers of the kernel you're running (`linux-headers`, or
whatever your distro calls the package) and the compiler that kernel was
built with.

    make
    sudo make install
    sudo modprobe xgi

`make install` puts `xgi.ko` in `/lib/modules/<version>/updates/`. To get
rid of it, delete that file and run `depmod -a`.

For another kernel: `make KDIR=/path/to/its/build`. If that kernel was
built with clang: `make LLVM=1`.

## What I built it against

| Kernel | | Compiler | What happened |
|---|---|---|---|
| v7.4-rc2 | ARM | clang | Builds. Loaded on my t5325, the console comes up. |
| v7.4-rc2 | x86-64 | clang | Builds. Never loaded, I have no x86 box with the chip. |
| v7.3.3 | x86-64 | gcc | Builds. Never loaded, same reason. |

Older than 7.3 I haven't tried. If it doesn't build on yours, send me the
error.

## compat/

The driver is written for v7.4. v7.3 lacks one header that it includes,
and `compat/` has a three-line stand-in for it. A kernel that has the
real header never reads the stand-in. The driver's own files are the
same either way.

## Things that will bite

- With Secure Boot on, most distro kernels refuse a module that isn't
  signed. Sign it with your own key, or turn Secure Boot off for the
  test.
- The kernel log says `loading out-of-tree module taints kernel`. That's
  what an out-of-tree module does.
- The kernel needs DRM with the SHMEM helper and `i2c-algo-bit`. Distro
  kernels have both.

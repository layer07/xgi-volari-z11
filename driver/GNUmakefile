# SPDX-License-Identifier: GPL-2.0-only
# Builds the driver outside a kernel tree, against the headers of an installed kernel.
# The Makefile next to this file is the kernel's own. Kbuild reads that one.

KDIR ?= /lib/modules/$(shell uname -r)/build

# The kernel's headers come first on the include path. compat/ fills in what an older kernel lacks.
XGI_FLAGS := CONFIG_DRM_XGI=m KCFLAGS=-I$(CURDIR)/compat

modules modules_install clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) $(XGI_FLAGS) $@

install: modules_install
	depmod -a

.DEFAULT_GOAL := modules
.PHONY: modules modules_install clean install

/* SPDX-License-Identifier: GPL-2.0-only */
/* The compiler finds this file only on a kernel without a drm_panic_helper.h of its own (before v7.4). */
#ifndef XGI_COMPAT_DRM_PANIC_HELPER_H
#define XGI_COMPAT_DRM_PANIC_HELPER_H

/* Those kernels draw the panic screen without an entry in struct drm_plane_funcs. */
#define DRM_PANIC_PLANE_FUNCS	.late_register = NULL

#endif

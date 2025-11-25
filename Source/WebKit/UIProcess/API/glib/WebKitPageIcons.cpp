/*
 * Copyright (C) 2025 Igalia S.L.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

#include "config.h"
#include "WebKitPageIcons.h"

#if ENABLE(2022_GLIB_API)

#include "WebKitImage.h"
#include <wtf/Vector.h>
#include <wtf/glib/GRefPtr.h>
#include <wtf/glib/WTFGType.h>

/**
 * WebKitPageIcons: (ref-func webkit_page_icons_ref) (unref-func webkit_page_icons_unref)
 *
 * Represents the set of icons associated with a page.
 *
 * Since: 2.52
 */

struct _WebKitPageIcons {
    Vector<GRefPtr<WebKitImage>> images;
    int referenceCount { 1 };
};

G_DEFINE_BOXED_TYPE(WebKitPageIcons, webkit_page_icons, webkit_page_icons_ref, webkit_page_icons_unref)

WebKitPageIcons* webkitPageIconsCreate(Vector<GRefPtr<WebKitImage>>&& images)
{
    WebKitPageIcons* pageIcons = static_cast<WebKitPageIcons*>(fastMalloc(sizeof(WebKitPageIcons)));
    new (pageIcons) WebKitPageIcons { WTFMove(images) };
    return pageIcons;
}

WebKitPageIcons* webkit_page_icons_ref(WebKitPageIcons* pageIcons)
{
    g_return_val_if_fail(pageIcons, nullptr);
    g_atomic_int_inc(&pageIcons->referenceCount);
    return pageIcons;
}

void webkit_page_icons_unref(WebKitPageIcons* pageIcons)
{
    g_return_if_fail(pageIcons);
    if (g_atomic_int_dec_and_test(&pageIcons->referenceCount)) {
        pageIcons->~WebKitPageIcons();
        fastFree(pageIcons);
    }
}

/**
 * webkit_page_icons_get_n_images:
 * @page_icons: a #WebKitPageIcons
 *
 * Returns: The number if icon images.
 */
gsize webkit_page_icons_get_n_images(WebKitPageIcons* pageIcons)
{
    g_return_val_if_fail(pageIcons, 0);

    return pageIcons->images.size();
}

/**
 * webkit_page_icons_get_image:
 * @page_icons: a #WebKitPageIcons
 * @index:
 *
 * Returns: (transfer none): The image for the icon at the given @index.
 */
WebKitImage* webkit_page_icons_get_image(WebKitPageIcons* pageIcons, gsize index)
{
    g_return_val_if_fail(pageIcons, nullptr);
    g_return_val_if_fail(index < pageIcons->images.size(), nullptr);

    return pageIcons->images[index].get();
}

#endif // ENABLE(2022_GLIB_API)

/*
 * Copyright (C) 2025 Apple Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#pragma once

#include <WebCore/CopyImageOptions.h>
#include <WebCore/HDRImageGainMap.h>
#include <WebCore/IntSize.h>
#include <WebCore/SharedMemory.h>
#include <wtf/ArgumentCoder.h>
#include <wtf/ThreadSafeRefCounted.h>

namespace WebCore {

struct CVPixelBufferPlaneInfo {
    size_t baseAddressOffset;
    size_t width;
    size_t height;
    size_t bytesPerRow;
};

class ShareableCVPixelBufferConfiguration {
public:
    ShareableCVPixelBufferConfiguration(const ShareableCVPixelBufferConfiguration&) = default;
    ShareableCVPixelBufferConfiguration(ShareableCVPixelBufferConfiguration&&) = default;
    ShareableCVPixelBufferConfiguration(const RetainPtr<CVPixelBufferRef>&);
    WEBCORE_EXPORT ShareableCVPixelBufferConfiguration(const IntSize&, unsigned pixelFormat, unsigned bytesPerRow, Vector<CVPixelBufferPlaneInfo>&& , RetainPtr<CFDictionaryRef>&& attributes);

    ShareableCVPixelBufferConfiguration& operator=(ShareableCVPixelBufferConfiguration&&) = default;

    IntSize size() const { return m_size; }
    unsigned pixelFormat() const { return m_pixelFormat; }
    unsigned bytesPerRow() const { ASSERT(!m_bytesPerRow.hasOverflowed()); return m_bytesPerRow; }
    const Vector<CVPixelBufferPlaneInfo>& planesInfo() const { return m_planesInfo; }
    CFDictionaryRef attributes() const { return m_attributes.get(); }

private:
    friend struct IPC::ArgumentCoder<ShareableCVPixelBufferConfiguration>;

    static Vector<CVPixelBufferPlaneInfo> pixelBufferPlanesInfo(const RetainPtr<CVPixelBufferRef>&);

    IntSize m_size;
    unsigned m_pixelFormat;
    CheckedUint32 m_bytesPerRow;
    Vector<CVPixelBufferPlaneInfo> m_planesInfo;
    RetainPtr<CFDictionaryRef> m_attributes;
};

class ShareableCVPixelBufferHandle  {
public:
    ShareableCVPixelBufferHandle(ShareableCVPixelBufferHandle&&) = default;
    explicit ShareableCVPixelBufferHandle(const ShareableCVPixelBufferHandle&) = default;
    WEBCORE_EXPORT ShareableCVPixelBufferHandle(SharedMemory::Handle&&, const ShareableCVPixelBufferConfiguration&);

    ShareableCVPixelBufferHandle& operator=(ShareableCVPixelBufferHandle&&) = default;

    SharedMemory::Handle& handle() { return m_handle; }

private:
    friend struct IPC::ArgumentCoder<ShareableCVPixelBufferHandle>;
    friend class ShareableCVPixelBuffer;

    SharedMemory::Handle m_handle;
    ShareableCVPixelBufferConfiguration m_configuration;
};

class ShareableCVPixelBuffer : public ThreadSafeRefCounted<ShareableCVPixelBuffer> {
public:
    using Handle = ShareableCVPixelBufferHandle;

    WEBCORE_EXPORT static RefPtr<ShareableCVPixelBuffer> create(const RetainPtr<CVPixelBufferRef>&);

    WEBCORE_EXPORT static RefPtr<ShareableCVPixelBuffer> create(Handle&&, SharedMemory::Protection);

    WEBCORE_EXPORT std::optional<Handle> createHandle(SharedMemory::Protection = SharedMemory::Protection::ReadWrite) const;

    // Create a ReadOnly handle.
    WEBCORE_EXPORT std::optional<Handle> createReadOnlyHandle() const;

    WEBCORE_EXPORT RetainPtr<CVPixelBufferRef> createPlatformPixelBuffer(BackingStoreCopy copyBehavior);

private:
    ShareableCVPixelBuffer(ShareableCVPixelBufferConfiguration&&, Ref<SharedMemory>&&);

    RetainPtr<CVPixelBufferRef> createPlatformPixelBufferWithBytes(BackingStoreCopy);
    RetainPtr<CVPixelBufferRef> createPlatformPixelBufferWithPlanarBytes(BackingStoreCopy);

    ShareableCVPixelBufferConfiguration m_configuration;
    const Ref<SharedMemory> m_sharedMemory;
};

} // namespace WebCore

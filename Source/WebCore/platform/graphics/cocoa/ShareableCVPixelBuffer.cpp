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
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "config.h"
#include "ShareableCVPixelBuffer.h"

#if USE(CG)

#include "CVUtilities.h"
#include "CoreVideoSoftLink.h"

namespace WebCore {

ShareableCVPixelBufferConfiguration::ShareableCVPixelBufferConfiguration(const RetainPtr<CVPixelBufferRef>& pixelBuffer)
    : m_size(CVPixelBufferGetWidth(pixelBuffer.get()), CVPixelBufferGetHeight(pixelBuffer.get()))
    , m_pixelFormat(CVPixelBufferGetPixelFormatType(pixelBuffer.get()))
    , m_bytesPerRow(CVPixelBufferGetBytesPerRow(pixelBuffer.get()))
    , m_planesInfo(pixelBufferPlanesInfo(pixelBuffer))
    , m_attributes(adoptCF(CVPixelBufferCopyCreationAttributes(pixelBuffer.get())))
{
}

ShareableCVPixelBufferConfiguration::ShareableCVPixelBufferConfiguration(const IntSize& size, unsigned pixelFormat, unsigned bytesPerRow, Vector<CVPixelBufferPlaneInfo>&& planesInfo, RetainPtr<CFDictionaryRef>&& attributes)
    : m_size(size)
    , m_pixelFormat(pixelFormat)
    , m_bytesPerRow(bytesPerRow)
    , m_planesInfo(WTFMove(planesInfo))
    , m_attributes(WTFMove(attributes))
{
}

Vector<CVPixelBufferPlaneInfo> ShareableCVPixelBufferConfiguration::pixelBufferPlanesInfo(const RetainPtr<CVPixelBufferRef>& pixelBuffer)
{
    if (!CVPixelBufferIsPlanar(pixelBuffer.get()))
        return { };

    unsigned planeCount = CVPixelBufferGetPlaneCount(pixelBuffer.get());
    if (!planeCount)
        return { };

    Vector<CVPixelBufferPlaneInfo> planesInfo;
    planesInfo.reserveCapacity(planeCount);

    CVPixelBufferLockBaseAddress(pixelBuffer.get(), 0);

    auto* baseAddress = static_cast<uint8_t*>(CVPixelBufferGetBaseAddress(pixelBuffer.get()));

    for (unsigned planeIndex = 0; planeIndex < planeCount; ++planeIndex) {
        size_t baseAddressOffset = static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixelBuffer.get(), planeIndex)) - baseAddress;
        size_t width = CVPixelBufferGetWidthOfPlane(pixelBuffer.get(), planeIndex);
        size_t height = CVPixelBufferGetHeightOfPlane(pixelBuffer.get(), planeIndex);
        size_t bytesPerRow = CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer.get(), planeIndex);

        planesInfo.append({ baseAddressOffset, width, height, bytesPerRow });
    }

    CVPixelBufferUnlockBaseAddress(pixelBuffer.get(), 0);

    return planesInfo;
}

ShareableCVPixelBufferHandle::ShareableCVPixelBufferHandle(SharedMemory::Handle&& handle, const ShareableCVPixelBufferConfiguration& configuration)
    : m_handle(WTFMove(handle))
    , m_configuration(configuration)
{
}

RefPtr<ShareableCVPixelBuffer> ShareableCVPixelBuffer::create(const RetainPtr<CVPixelBufferRef>& pixelBuffer)
{
    auto configuration = ShareableCVPixelBufferConfiguration(pixelBuffer);

    CVPixelBufferLockBaseAddress(pixelBuffer.get(), 0);
    size_t pixelBufferSize = CVPixelBufferGetDataSize(pixelBuffer.get());
    auto base = CVPixelBufferGetBaseAddress(pixelBuffer.get());
    auto bytes = unsafeMakeSpan(static_cast<const uint8_t*>(base), pixelBufferSize);
    if (!bytes.size())
        return nullptr;

    RefPtr sharedMemory = SharedMemory::allocate(bytes.size());
    if (sharedMemory)
        memcpySpan(sharedMemory->mutableSpan(), bytes);

    CVPixelBufferUnlockBaseAddress(pixelBuffer.get(), 0);
    if (!sharedMemory)
        return nullptr;

    return adoptRef(new ShareableCVPixelBuffer(WTFMove(configuration), sharedMemory.releaseNonNull()));
}

RefPtr<ShareableCVPixelBuffer> ShareableCVPixelBuffer::create(Handle&& handle, SharedMemory::Protection protection)
{
    auto sharedMemory = SharedMemory::map(WTFMove(handle.m_handle), protection);
    if (!sharedMemory)
        return nullptr;

    return adoptRef(new ShareableCVPixelBuffer(WTFMove(handle.m_configuration), sharedMemory.releaseNonNull()));
}

ShareableCVPixelBuffer::ShareableCVPixelBuffer(ShareableCVPixelBufferConfiguration&& configuration, Ref<SharedMemory>&& sharedMemory)
    : m_configuration(WTFMove(configuration))
    , m_sharedMemory(WTFMove(sharedMemory))
{
}

auto ShareableCVPixelBuffer::createHandle(SharedMemory::Protection protection) const -> std::optional<Handle>
{
    auto handle = m_sharedMemory->createHandle(protection);
    if (!handle)
        return std::nullopt;

    return { Handle(WTFMove(*handle), m_configuration) };
}

auto ShareableCVPixelBuffer::createReadOnlyHandle() const -> std::optional<Handle>
{
    return createHandle(SharedMemory::Protection::ReadOnly);
}

RetainPtr<CVPixelBufferRef> ShareableCVPixelBuffer::createPlatformPixelBufferWithBytes(BackingStoreCopy)
{
    size_t width = m_configuration.size().width();
    size_t height = m_configuration.size().height();
    unsigned pixelFormat = m_configuration.pixelFormat();

    void* baseAddress = m_sharedMemory->mutableSpan().data();
    unsigned bytesPerRow = m_configuration.bytesPerRow();

    auto derefBuffer = [] (void* context, const void*) {
        static_cast<ShareableCVPixelBuffer*>(context)->deref();
    };

    RetainPtr attributes = m_configuration.attributes();

    CVPixelBufferRef pixelBuffer;

    auto status = CVPixelBufferCreateWithBytes(
        kCFAllocatorDefault,
        width,
        height,
        pixelFormat,
        baseAddress,
        bytesPerRow,
        derefBuffer,
        this,
        attributes.get(),
        &pixelBuffer);

    if (!pixelBuffer)
        return nullptr;

    ref(); // Balanced by deref above.

    ASSERT_UNUSED(status, !status);
    return adoptCF(pixelBuffer);
}

RetainPtr<CVPixelBufferRef> ShareableCVPixelBuffer::createPlatformPixelBufferWithPlanarBytes(BackingStoreCopy)
{
    size_t width = m_configuration.size().width();
    size_t height = m_configuration.size().height();
    unsigned pixelFormat = m_configuration.pixelFormat();

    WTF_ALLOW_UNSAFE_BUFFER_USAGE_BEGIN
    auto* baseAddress = static_cast<uint8_t*>(m_sharedMemory->mutableSpan().data());
    WTF_ALLOW_UNSAFE_BUFFER_USAGE_END

    size_t dataSize = m_sharedMemory->mutableSpan().size();

    size_t numberOfPlanes = m_configuration.planesInfo().size();

    Vector<void*> planeBaseAddress;
    Vector<size_t> planeWidth;
    Vector<size_t> planeHeight;
    Vector<size_t> planeBytesPerRow;

    for (const auto& planeInfo : m_configuration.planesInfo()) {
        planeBaseAddress.append(baseAddress + planeInfo.baseAddressOffset);
        planeWidth.append(planeInfo.width);
        planeHeight.append(planeInfo.height);
        planeBytesPerRow.append(planeInfo.bytesPerRow);
    }

    auto derefBuffer = [] (void* context, const void*, size_t, size_t, const void**) {
        static_cast<ShareableCVPixelBuffer*>(context)->deref();
    };

    RetainPtr attributes = m_configuration.attributes();

    CVPixelBufferRef pixelBuffer;

    auto status = CVPixelBufferCreateWithPlanarBytes(
        kCFAllocatorDefault,
        width,
        height,
        pixelFormat,
        baseAddress,
        dataSize,
        numberOfPlanes,
        planeBaseAddress.mutableSpan().data(),
        planeWidth.mutableSpan().data(),
        planeHeight.mutableSpan().data(),
        planeBytesPerRow.mutableSpan().data(),
        derefBuffer,
        this,
        attributes.get(),
        &pixelBuffer);

    if (!pixelBuffer)
        return nullptr;

    ref(); // Balanced by deref above.

    ASSERT_UNUSED(status, !status);
    return adoptCF(pixelBuffer);
}

RetainPtr<CVPixelBufferRef> ShareableCVPixelBuffer::createPlatformPixelBuffer(BackingStoreCopy copyBehavior)
{
    if (m_configuration.planesInfo().isEmpty())
        return createPlatformPixelBufferWithBytes(copyBehavior);
    return createPlatformPixelBufferWithPlanarBytes(copyBehavior);
}

} // namespace WebCore

#endif // USE(CG)

/*
MIT License

Copyright (c) 2026 Patoke

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include "..\inc\headers.hpp"
#include "..\inc\Renderer.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

unsigned char* dataStart;
unsigned char *dataCurr;
unsigned char *dataEnd;

DXGI_FORMAT Renderer::textureFormats[] = { 
    DXGI_FORMAT_R8G8B8A8_UNORM, 
    DXGI_FORMAT_UNKNOWN 
};

// these are here because they are used before they are defined
// its fine like that and the order of everything matches ida so we have to put these here
//
//void user_flush_data(png_struct_def *png_ptr);
//void user_write_data(png_struct_def *png_ptr, unsigned char *src, size_t length);
//
void Renderer::GrowTexturePool(size_t extraSlots)
{
    const size_t oldCapacity = m_textures.size();
    m_textures.resize(oldCapacity + extraSlots);
    TracePoolGrowth("texture pool", oldCapacity, oldCapacity + extraSlots);
}

HRESULT Renderer::LoadTextureData(
    BYTE* pbData,
    DWORD dwBytes,
    D3DXIMAGE_INFO* pSrcInfo,
    int** ppDataOut)
{
    PROFILER_SCOPE("Renderer::LoadTextureData_Memory",
        "LoadTextureData_Memory", MP_PURPLE4);

    if (!pbData || !pSrcInfo || !ppDataOut)
        return E_INVALIDARG;

    *ppDataOut = nullptr;

    int width = 0;
    int height = 0;
    int comp = 0;

    unsigned char* data = stbi_load_from_memory(
        pbData,
        static_cast<int>(dwBytes),
        &width,
        &height,
        &comp,
        4
    );

    if (!data)
        return E_FAIL;

    // Convert RGBA to BGRA
    for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i)
    {
        std::swap(data[i * 4], data[i * 4 + 2]);
    }

    *ppDataOut = reinterpret_cast<int*>(data);

    pSrcInfo->Width = width;
    pSrcInfo->Height = height;

    return S_OK;
}

HRESULT Renderer::LoadTextureData(
    const char* szFilename,
    D3DXIMAGE_INFO* pSrcInfo,
    int** ppDataOut)
{
    PROFILER_SCOPE("Renderer::LoadTextureData_File",
        "LoadTextureData_File", MP_PURPLE4);

    if (!szFilename || !pSrcInfo || !ppDataOut)
        return E_INVALIDARG;

    *ppDataOut = nullptr;

    int width = 0;
    int height = 0;
    int comp = 0;

    uint8_t* data = stbi_load(
        szFilename,
        &width,
        &height,
        &comp,
        4
    );

    if (!data)
        return E_FAIL;

    // Convert RGBA to BGRA
    for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i)
    {
        std::swap(data[i * 4], data[i * 4 + 2]);
    }

    *ppDataOut = reinterpret_cast<int*>(data);

    pSrcInfo->Width = width;
    pSrcInfo->Height = height;

    return S_OK;
}

HRESULT Renderer::SaveTextureData(const char* szFilename, D3DXIMAGE_INFO* pSrcInfo, int* ppDataOut)
{
    PROFILER_SCOPE("Renderer::SaveTextureData", "SaveTextureData", MP_PURPLE4);
    //png_image image;
    //memset(&image, 0, sizeof(image));

    //image.width = pSrcInfo->Width;
    //image.height = pSrcInfo->Height;
    //image.version = PNG_IMAGE_VERSION;
    //image.format = PNG_FORMAT_RGBA;

    //png_image_write_to_file(&image, szFilename, NULL, ppDataOut, NULL, NULL);

    stbi_write_png(szFilename, pSrcInfo->Width, pSrcInfo->Height, 4, ppDataOut, pSrcInfo->Width * 4);

    return S_OK;
}

HRESULT Renderer::SaveTextureDataToMemory(void* pOutput, int outputCapacity, int* outputLength, int width, int height, int* ppDataIn)
{
    /*PROFILER_SCOPE("Renderer::SaveTextureDataToMemory", "SaveTextureDataToMemory", MP_PURPLE4);
    png_image image;
    memset(&image, 0, sizeof(image));

    image.width = width;
    image.height = height;
    dataEnd = (BYTE *)pOutput + outputCapacity;
    image.version = PNG_IMAGE_VERSION;
    image.format = PNG_FORMAT_RGBA;
    dataStart = (BYTE*)pOutput;
    dataCurr = (BYTE*)pOutput;

    png_image_write_to_stdio(&image, NULL, NULL, ppDataIn, NULL, NULL, user_write_data, user_flush_data);

    *outputLength = (int)(dataCurr - dataStart);*/

    PROFILER_SCOPE("Renderer::SaveTextureDataToMemory", "SaveTextureDataToMemory", MP_PURPLE4);

    if (!pOutput || !outputLength || !ppDataIn ||
        width <= 0 || height <= 0)
        return E_INVALIDARG;

    int pngLength = 0;

    unsigned char* pngData = stbi_write_png_to_mem(
        reinterpret_cast<unsigned char*>(ppDataIn),
        width * 4,
        width,
        height,
        4,
        &pngLength
    );

    if (!pngData)
        return E_FAIL;

    if (pngLength > outputCapacity)
    {
        STBIW_FREE(pngData);
        return E_FAIL;
    }

    memcpy(pOutput, pngData, pngLength);

    *outputLength = pngLength;

    STBIW_FREE(pngData);

    return S_OK;
}

void Renderer::TextureBind(int idx)
{
    PROFILER_SCOPE("Renderer::TextureBind", "TextureBind", MP_PURPLE4);
    if (idx == -1)
        idx = defaultTextureIndex;

    Context& c = getContext();

    if (c.commandBuffer && c.commandBuffer->isActive)
        c.commandBuffer->BindTexture(idx);

    c.textureIdx = idx;
    c.m_pDeviceContext->PSSetShaderResources(0, 1, &m_textures[idx].view);

    UpdateTextureState(false);
}

void Renderer::TextureBindVertex(int idx)
{
    PROFILER_SCOPE("Renderer::TextureBindVertex", "TextureBindVertex", MP_PURPLE4);
    if (idx == -1)
        idx = defaultTextureIndex;

    Context& c = getContext();

    c.textureIdx = idx;
    c.m_pDeviceContext->VSSetShaderResources(0, 1, &m_textures[idx].view);

    UpdateTextureState(true);
}

int Renderer::TextureCreate()
{
    PROFILER_SCOPE("Renderer::TextureCreate", "TextureCreate", MP_PURPLE4);
    const std::uint32_t poolSize = static_cast<std::uint32_t>(m_textures.size());
    std::uint32_t slot = m_textureScanHint;

    while (slot < poolSize && m_textures[slot].allocated)
        ++slot;

    if (slot >= poolSize)
    {
        GrowTexturePool(MAX_TEXTURES);
        slot = poolSize;
    }

    Texture& texture = m_textures[slot];
    texture.allocated = true;
    texture.texture = NULL;
    texture.view = NULL;
    texture.textureFlags = 0;
    texture.mipLevels = 0;
    texture.textureFormat = 0;
    texture.samplerParams = 0;

    m_textureScanHint = slot + 1;
    return static_cast<int>(slot);
}

void Renderer::TextureData(int width, int height, void* data, int level, C4JRender::eTextureFormat format)
{
    PROFILER_SCOPE("Renderer::TextureData", "TextureData", MP_PURPLE4);
    Context& c = getContext();
    int idx = c.textureIdx;

    m_textures[idx].textureFormat = format;

    if (level == 0)
    {
        D3D11_TEXTURE2D_DESC desc;
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = m_textures[idx].mipLevels;
        desc.ArraySize = 1;
        desc.Format = textureFormats[format];
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = 0;
        desc.MiscFlags = 0;

        m_pDevice->CreateTexture2D(&desc, NULL, &m_textures[idx].texture);
        m_pDevice->CreateShaderResourceView(m_textures[idx].texture, NULL, &m_textures[idx].view);
    }

    c.m_pDeviceContext->UpdateSubresource(
        m_textures[idx].texture,
        level,
        NULL,
        data,
        static_cast<UINT>(width * 4),
        static_cast<UINT>(width * height * 4)
    );
}

void Renderer::TextureDataUpdate(int xoffset, int yoffset, int width, int height, void* data, int level)
{
    PROFILER_SCOPE("Renderer::TextureDataUpdate", "TextureDataUpdate", MP_PURPLE4);
    Context& c = getContext();
    int idx = c.textureIdx;

    D3D11_TEXTURE2D_DESC desc = {};
    m_textures[idx].texture->GetDesc(&desc);

    D3D11_BOX box = {};
    box.left = xoffset;
    box.top = yoffset;
    box.right = xoffset + width;
    box.bottom = yoffset + height;
    box.front = 0;
    box.back = 1;

    c.m_pDeviceContext->UpdateSubresource(
        m_textures[idx].texture,
        level,
        &box,
        data,
        static_cast<UINT>(width * 4),
        static_cast<UINT>(width * height * 4)
    );
}

void Renderer::TextureDynamicUpdateEnd() {}
void Renderer::TextureDynamicUpdateStart() {}

void Renderer::TextureFree(int idx)
{
    PROFILER_SCOPE("Renderer::TextureFree", "TextureFree", MP_PURPLE4);
    if (idx < 0 || static_cast<std::uint32_t>(idx) >= m_textures.size())
        return;

    Texture& texture = m_textures[idx];
    if (texture.view)
        texture.view->Release();
    if (texture.texture)
        texture.texture->Release();
    texture = Texture();

    if (static_cast<std::uint32_t>(idx) < m_textureScanHint)
        m_textureScanHint = static_cast<std::uint32_t>(idx);
}

void Renderer::TextureGetStats() {}

ID3D11ShaderResourceView* Renderer::TextureGetTexture(int idx)
{
    if (idx < MAX_TEXTURES) {
        if (m_textures[idx].allocated) return m_textures[idx].view;
    }
    return NULL;
}

int Renderer::TextureGetTextureLevels()
{
    Context& c = getContext();
    return m_textures[c.textureIdx].mipLevels;
}

void Renderer::TextureSetParam(int param, int value)
{
    Context& c = getContext();
    int idx = c.textureIdx;

    switch (param)
    {
    case GL_TEXTURE_MIN_FILTER:
        m_textures[idx].samplerParams &= ~4u;
        if (value == GL_LINEAR)
            m_textures[idx].samplerParams |= 4u;
        break;
    case GL_TEXTURE_MAG_FILTER:
        m_textures[idx].samplerParams &= ~8u;
        if (value == GL_LINEAR)
            m_textures[idx].samplerParams |= 8u;
        break;
    case GL_TEXTURE_WRAP_S:
        m_textures[idx].samplerParams &= ~1u;
        if (value == GL_CLAMP)
            m_textures[idx].samplerParams |= 1u;
        break;
    case GL_TEXTURE_WRAP_T:
        m_textures[idx].samplerParams &= ~2u;
        if (value == GL_CLAMP)
            m_textures[idx].samplerParams |= 2u;
        break;
    }
}

void Renderer::TextureSetMipMapOptions(int distanceLevel, bool enabled)
{
    m_mipMapDistanceLevel = distanceLevel < 1 ? 1 : (distanceLevel > 5 ? 5 : distanceLevel);
    m_mipMapsEnabled = enabled;
}

void Renderer::TextureSetTextureLevels(int levels)
{
    Context& c = getContext();
    m_textures[c.textureIdx].mipLevels = levels;
}

void Renderer::UpdateTextureState(bool bVertex)
{
    Context& c = getContext();
    ID3D11SamplerState* pSampler = GetManagedSamplerState();

    if (bVertex)
        c.m_pDeviceContext->VSSetSamplers(0, 1, &pSampler);
    else
        c.m_pDeviceContext->PSSetSamplers(0, 1, &pSampler);
}

//void user_flush_data(png_struct_def* png_ptr) {}
//void user_write_data(png_struct_def* png_ptr, unsigned char* src, size_t length)
//{
//    int bytesToWrite = static_cast<int>(dataEnd - dataCurr);
//    if (static_cast<int>(length) < bytesToWrite)
//        bytesToWrite = (int)length;
//
//    std::memcpy(dataCurr, src, bytesToWrite);
//    dataCurr += bytesToWrite;
//}
//
//int user_write_data_bytes_written()
//{
//    return static_cast<int>(dataCurr - dataStart);
//}
//
//void user_write_data_init(unsigned char* pBuffer, int size)
//{
//    dataStart = pBuffer;
//    dataCurr = pBuffer;
//    dataEnd = pBuffer + size;
//}
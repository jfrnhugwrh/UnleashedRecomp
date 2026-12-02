//
// plume_d3d11.cpp
//
// EXPERIMENTAL Direct3D 11 backend for the plume render interface.
// See plume_d3d11.h for the feature replacement overview.
//

#if defined(_WIN32)

#include "plume_d3d11.h"
#include "d3d11_shader_compiler.h"

#include <algorithm>
#include <cassert>
#include <cstring>

// D3DCreateBlob is declared in d3dcompiler.h; <d3d11.h> only pulls in
// <d3dcommon.h>, so relying on the PCH for it is not portable.
#include <d3dcompiler.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace plume
{
    // ---------------------------------------------------------------------
    // Conversion helpers
    // ---------------------------------------------------------------------

    static DXGI_FORMAT ConvertFormat(RenderFormat format)
    {
        switch (format)
        {
        case RenderFormat::R32G32B32A32_TYPELESS:  return DXGI_FORMAT_R32G32B32A32_TYPELESS;
        case RenderFormat::R32G32B32A32_FLOAT:     return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case RenderFormat::R32G32B32A32_UINT:      return DXGI_FORMAT_R32G32B32A32_UINT;
        case RenderFormat::R32G32B32A32_SINT:      return DXGI_FORMAT_R32G32B32A32_SINT;
        case RenderFormat::R32G32B32_TYPELESS:     return DXGI_FORMAT_R32G32B32_TYPELESS;
        case RenderFormat::R32G32B32_FLOAT:        return DXGI_FORMAT_R32G32B32_FLOAT;
        case RenderFormat::R32G32B32_UINT:         return DXGI_FORMAT_R32G32B32_UINT;
        case RenderFormat::R32G32B32_SINT:         return DXGI_FORMAT_R32G32B32_SINT;
        case RenderFormat::R16G16B16A16_TYPELESS:  return DXGI_FORMAT_R16G16B16A16_TYPELESS;
        case RenderFormat::R16G16B16A16_FLOAT:     return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case RenderFormat::R16G16B16A16_UNORM:     return DXGI_FORMAT_R16G16B16A16_UNORM;
        case RenderFormat::R16G16B16A16_UINT:      return DXGI_FORMAT_R16G16B16A16_UINT;
        case RenderFormat::R16G16B16A16_SNORM:     return DXGI_FORMAT_R16G16B16A16_SNORM;
        case RenderFormat::R16G16B16A16_SINT:      return DXGI_FORMAT_R16G16B16A16_SINT;
        case RenderFormat::R32G32_TYPELESS:        return DXGI_FORMAT_R32G32_TYPELESS;
        case RenderFormat::R32G32_FLOAT:           return DXGI_FORMAT_R32G32_FLOAT;
        case RenderFormat::R32G32_UINT:            return DXGI_FORMAT_R32G32_UINT;
        case RenderFormat::R32G32_SINT:            return DXGI_FORMAT_R32G32_SINT;
        case RenderFormat::R8G8B8A8_TYPELESS:      return DXGI_FORMAT_R8G8B8A8_TYPELESS;
        case RenderFormat::R8G8B8A8_UNORM:         return DXGI_FORMAT_R8G8B8A8_UNORM;
        case RenderFormat::R8G8B8A8_UINT:          return DXGI_FORMAT_R8G8B8A8_UINT;
        case RenderFormat::R8G8B8A8_SNORM:         return DXGI_FORMAT_R8G8B8A8_SNORM;
        case RenderFormat::R8G8B8A8_SINT:          return DXGI_FORMAT_R8G8B8A8_SINT;
        case RenderFormat::B8G8R8A8_UNORM:         return DXGI_FORMAT_B8G8R8A8_UNORM;
        case RenderFormat::R16G16_TYPELESS:        return DXGI_FORMAT_R16G16_TYPELESS;
        case RenderFormat::R16G16_FLOAT:           return DXGI_FORMAT_R16G16_FLOAT;
        case RenderFormat::R16G16_UNORM:           return DXGI_FORMAT_R16G16_UNORM;
        case RenderFormat::R16G16_UINT:            return DXGI_FORMAT_R16G16_UINT;
        case RenderFormat::R16G16_SNORM:           return DXGI_FORMAT_R16G16_SNORM;
        case RenderFormat::R16G16_SINT:            return DXGI_FORMAT_R16G16_SINT;
        case RenderFormat::R32_TYPELESS:           return DXGI_FORMAT_R32_TYPELESS;
        case RenderFormat::D32_FLOAT:              return DXGI_FORMAT_D32_FLOAT;
        case RenderFormat::D32_FLOAT_S8_UINT:      return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        case RenderFormat::R32_FLOAT:              return DXGI_FORMAT_R32_FLOAT;
        case RenderFormat::R32_UINT:               return DXGI_FORMAT_R32_UINT;
        case RenderFormat::R32_SINT:               return DXGI_FORMAT_R32_SINT;
        case RenderFormat::R8G8_TYPELESS:          return DXGI_FORMAT_R8G8_TYPELESS;
        case RenderFormat::R8G8_UNORM:             return DXGI_FORMAT_R8G8_UNORM;
        case RenderFormat::R8G8_UINT:              return DXGI_FORMAT_R8G8_UINT;
        case RenderFormat::R8G8_SNORM:             return DXGI_FORMAT_R8G8_SNORM;
        case RenderFormat::R8G8_SINT:              return DXGI_FORMAT_R8G8_SINT;
        case RenderFormat::R16_TYPELESS:           return DXGI_FORMAT_R16_TYPELESS;
        case RenderFormat::R16_FLOAT:              return DXGI_FORMAT_R16_FLOAT;
        case RenderFormat::D16_UNORM:              return DXGI_FORMAT_D16_UNORM;
        case RenderFormat::R16_UNORM:              return DXGI_FORMAT_R16_UNORM;
        case RenderFormat::R16_UINT:               return DXGI_FORMAT_R16_UINT;
        case RenderFormat::R16_SNORM:              return DXGI_FORMAT_R16_SNORM;
        case RenderFormat::R16_SINT:               return DXGI_FORMAT_R16_SINT;
        case RenderFormat::R8_TYPELESS:            return DXGI_FORMAT_R8_TYPELESS;
        case RenderFormat::R8_UNORM:               return DXGI_FORMAT_R8_UNORM;
        case RenderFormat::R8_UINT:                return DXGI_FORMAT_R8_UINT;
        case RenderFormat::R8_SNORM:               return DXGI_FORMAT_R8_SNORM;
        case RenderFormat::R8_SINT:                return DXGI_FORMAT_R8_SINT;
        case RenderFormat::BC1_TYPELESS:           return DXGI_FORMAT_BC1_TYPELESS;
        case RenderFormat::BC1_UNORM:              return DXGI_FORMAT_BC1_UNORM;
        case RenderFormat::BC1_UNORM_SRGB:         return DXGI_FORMAT_BC1_UNORM_SRGB;
        case RenderFormat::BC2_TYPELESS:           return DXGI_FORMAT_BC2_TYPELESS;
        case RenderFormat::BC2_UNORM:              return DXGI_FORMAT_BC2_UNORM;
        case RenderFormat::BC2_UNORM_SRGB:         return DXGI_FORMAT_BC2_UNORM_SRGB;
        case RenderFormat::BC3_TYPELESS:           return DXGI_FORMAT_BC3_TYPELESS;
        case RenderFormat::BC3_UNORM:              return DXGI_FORMAT_BC3_UNORM;
        case RenderFormat::BC3_UNORM_SRGB:         return DXGI_FORMAT_BC3_UNORM_SRGB;
        case RenderFormat::BC4_TYPELESS:           return DXGI_FORMAT_BC4_TYPELESS;
        case RenderFormat::BC4_UNORM:              return DXGI_FORMAT_BC4_UNORM;
        case RenderFormat::BC4_SNORM:              return DXGI_FORMAT_BC4_SNORM;
        case RenderFormat::BC5_TYPELESS:           return DXGI_FORMAT_BC5_TYPELESS;
        case RenderFormat::BC5_UNORM:              return DXGI_FORMAT_BC5_UNORM;
        case RenderFormat::BC5_SNORM:              return DXGI_FORMAT_BC5_SNORM;
        case RenderFormat::BC6H_TYPELESS:          return DXGI_FORMAT_BC6H_TYPELESS;
        case RenderFormat::BC6H_UF16:              return DXGI_FORMAT_BC6H_UF16;
        case RenderFormat::BC6H_SF16:              return DXGI_FORMAT_BC6H_SF16;
        case RenderFormat::BC7_TYPELESS:           return DXGI_FORMAT_BC7_TYPELESS;
        case RenderFormat::BC7_UNORM:              return DXGI_FORMAT_BC7_UNORM;
        case RenderFormat::BC7_UNORM_SRGB:         return DXGI_FORMAT_BC7_UNORM_SRGB;
        default:                                   return DXGI_FORMAT_UNKNOWN;
        }
    }

    static D3D11_BLEND ConvertBlend(RenderBlend blend)
    {
        switch (blend)
        {
        case RenderBlend::ZERO:              return D3D11_BLEND_ZERO;
        case RenderBlend::ONE:               return D3D11_BLEND_ONE;
        case RenderBlend::SRC_COLOR:         return D3D11_BLEND_SRC_COLOR;
        case RenderBlend::INV_SRC_COLOR:     return D3D11_BLEND_INV_SRC_COLOR;
        case RenderBlend::SRC_ALPHA:         return D3D11_BLEND_SRC_ALPHA;
        case RenderBlend::INV_SRC_ALPHA:     return D3D11_BLEND_INV_SRC_ALPHA;
        case RenderBlend::DEST_ALPHA:        return D3D11_BLEND_DEST_ALPHA;
        case RenderBlend::INV_DEST_ALPHA:    return D3D11_BLEND_INV_DEST_ALPHA;
        case RenderBlend::DEST_COLOR:        return D3D11_BLEND_DEST_COLOR;
        case RenderBlend::INV_DEST_COLOR:    return D3D11_BLEND_INV_DEST_COLOR;
        case RenderBlend::SRC_ALPHA_SAT:     return D3D11_BLEND_SRC_ALPHA_SAT;
        case RenderBlend::BLEND_FACTOR:      return D3D11_BLEND_BLEND_FACTOR;
        case RenderBlend::INV_BLEND_FACTOR:  return D3D11_BLEND_INV_BLEND_FACTOR;
        case RenderBlend::SRC1_COLOR:        return D3D11_BLEND_SRC1_COLOR;
        case RenderBlend::INV_SRC1_COLOR:    return D3D11_BLEND_INV_SRC1_COLOR;
        case RenderBlend::SRC1_ALPHA:        return D3D11_BLEND_SRC1_ALPHA;
        case RenderBlend::INV_SRC1_ALPHA:    return D3D11_BLEND_INV_SRC1_ALPHA;
        default:                             return D3D11_BLEND_ONE;
        }
    }

    static D3D11_BLEND_OP ConvertBlendOp(RenderBlendOperation op)
    {
        switch (op)
        {
        case RenderBlendOperation::ADD:          return D3D11_BLEND_OP_ADD;
        case RenderBlendOperation::SUBTRACT:     return D3D11_BLEND_OP_SUBTRACT;
        case RenderBlendOperation::REV_SUBTRACT: return D3D11_BLEND_OP_REV_SUBTRACT;
        case RenderBlendOperation::MIN:          return D3D11_BLEND_OP_MIN;
        case RenderBlendOperation::MAX:          return D3D11_BLEND_OP_MAX;
        default:                                 return D3D11_BLEND_OP_ADD;
        }
    }

    static D3D11_COMPARISON_FUNC ConvertComparison(RenderComparisonFunction func)
    {
        switch (func)
        {
        case RenderComparisonFunction::NEVER:          return D3D11_COMPARISON_NEVER;
        case RenderComparisonFunction::LESS:           return D3D11_COMPARISON_LESS;
        case RenderComparisonFunction::EQUAL:          return D3D11_COMPARISON_EQUAL;
        case RenderComparisonFunction::LESS_EQUAL:     return D3D11_COMPARISON_LESS_EQUAL;
        case RenderComparisonFunction::GREATER:        return D3D11_COMPARISON_GREATER;
        case RenderComparisonFunction::NOT_EQUAL:      return D3D11_COMPARISON_NOT_EQUAL;
        case RenderComparisonFunction::GREATER_EQUAL:  return D3D11_COMPARISON_GREATER_EQUAL;
        case RenderComparisonFunction::ALWAYS:         return D3D11_COMPARISON_ALWAYS;
        default:                                       return D3D11_COMPARISON_ALWAYS;
        }
    }

    static D3D11_STENCIL_OP ConvertStencilOp(RenderStencilOp op)
    {
        switch (op)
        {
        case RenderStencilOp::KEEP:                return D3D11_STENCIL_OP_KEEP;
        case RenderStencilOp::ZERO:                return D3D11_STENCIL_OP_ZERO;
        case RenderStencilOp::REPLACE:             return D3D11_STENCIL_OP_REPLACE;
        case RenderStencilOp::INCREMENT_AND_CLAMP: return D3D11_STENCIL_OP_INCR_SAT;
        case RenderStencilOp::DECREMENT_AND_CLAMP: return D3D11_STENCIL_OP_DECR_SAT;
        case RenderStencilOp::INVERT:              return D3D11_STENCIL_OP_INVERT;
        case RenderStencilOp::INCREMENT_AND_WRAP:  return D3D11_STENCIL_OP_INCR;
        case RenderStencilOp::DECREMENT_AND_WRAP:  return D3D11_STENCIL_OP_DECR;
        default:                                   return D3D11_STENCIL_OP_KEEP;
        }
    }

    static D3D11_TEXTURE_ADDRESS_MODE ConvertAddressMode(RenderTextureAddressMode mode)
    {
        switch (mode)
        {
        case RenderTextureAddressMode::WRAP:        return D3D11_TEXTURE_ADDRESS_WRAP;
        case RenderTextureAddressMode::MIRROR:      return D3D11_TEXTURE_ADDRESS_MIRROR;
        case RenderTextureAddressMode::CLAMP:       return D3D11_TEXTURE_ADDRESS_CLAMP;
        case RenderTextureAddressMode::BORDER:      return D3D11_TEXTURE_ADDRESS_BORDER;
        case RenderTextureAddressMode::MIRROR_ONCE: return D3D11_TEXTURE_ADDRESS_MIRROR_ONCE;
        default:                                    return D3D11_TEXTURE_ADDRESS_WRAP;
        }
    }

    static D3D11_PRIMITIVE_TOPOLOGY ConvertTopology(RenderPrimitiveTopology topology)
    {
        switch (topology)
        {
        case RenderPrimitiveTopology::POINT_LIST:     return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
        case RenderPrimitiveTopology::LINE_LIST:      return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
        case RenderPrimitiveTopology::LINE_STRIP:     return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        case RenderPrimitiveTopology::TRIANGLE_LIST:  return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        case RenderPrimitiveTopology::TRIANGLE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        // D3D11 has no triangle fans; the caller converts them.
        default:                                      return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        }
    }

    static uint8_t ConvertColorWriteMask(uint8_t mask)
    {
        uint8_t result = 0;
        if (mask & uint8_t(RenderColorWriteEnable::RED))   result |= D3D11_COLOR_WRITE_ENABLE_RED;
        if (mask & uint8_t(RenderColorWriteEnable::GREEN)) result |= D3D11_COLOR_WRITE_ENABLE_GREEN;
        if (mask & uint8_t(RenderColorWriteEnable::BLUE))  result |= D3D11_COLOR_WRITE_ENABLE_BLUE;
        if (mask & uint8_t(RenderColorWriteEnable::ALPHA)) result |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
        return result;
    }

    static DXGI_FORMAT ConvertTextureResourceFormat(RenderFormat format)
    {
        switch (format)
        {
        case RenderFormat::D32_FLOAT:         return DXGI_FORMAT_R32_TYPELESS;
        case RenderFormat::D32_FLOAT_S8_UINT: return DXGI_FORMAT_R32G8X24_TYPELESS;
        case RenderFormat::D16_UNORM:         return DXGI_FORMAT_R16_TYPELESS;
        default:                              return ConvertFormat(format);
        }
    }

    static DXGI_FORMAT ConvertShaderResourceViewFormat(RenderFormat format)
    {
        switch (format)
        {
        case RenderFormat::R32G32B32A32_TYPELESS: return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case RenderFormat::R32G32B32_TYPELESS:    return DXGI_FORMAT_R32G32B32_FLOAT;
        case RenderFormat::R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case RenderFormat::R32G32_TYPELESS:       return DXGI_FORMAT_R32G32_FLOAT;
        case RenderFormat::R8G8B8A8_TYPELESS:     return DXGI_FORMAT_R8G8B8A8_UNORM;
        case RenderFormat::R16G16_TYPELESS:       return DXGI_FORMAT_R16G16_FLOAT;
        case RenderFormat::R32_TYPELESS:
        case RenderFormat::D32_FLOAT:             return DXGI_FORMAT_R32_FLOAT;
        case RenderFormat::D32_FLOAT_S8_UINT:     return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        case RenderFormat::R8G8_TYPELESS:         return DXGI_FORMAT_R8G8_UNORM;
        case RenderFormat::R16_TYPELESS:
        case RenderFormat::D16_UNORM:             return DXGI_FORMAT_R16_UNORM;
        case RenderFormat::R8_TYPELESS:           return DXGI_FORMAT_R8_UNORM;
        case RenderFormat::BC1_TYPELESS:          return DXGI_FORMAT_BC1_UNORM;
        case RenderFormat::BC2_TYPELESS:          return DXGI_FORMAT_BC2_UNORM;
        case RenderFormat::BC3_TYPELESS:          return DXGI_FORMAT_BC3_UNORM;
        case RenderFormat::BC4_TYPELESS:          return DXGI_FORMAT_BC4_UNORM;
        case RenderFormat::BC5_TYPELESS:          return DXGI_FORMAT_BC5_UNORM;
        case RenderFormat::BC6H_TYPELESS:         return DXGI_FORMAT_BC6H_UF16;
        case RenderFormat::BC7_TYPELESS:          return DXGI_FORMAT_BC7_UNORM;
        default:                                  return ConvertFormat(format);
        }
    }

    static DXGI_FORMAT ConvertDepthStencilViewFormat(RenderFormat format)
    {
        switch (format)
        {
        case RenderFormat::R32_TYPELESS:
        case RenderFormat::D32_FLOAT:         return DXGI_FORMAT_D32_FLOAT;
        case RenderFormat::D32_FLOAT_S8_UINT: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        case RenderFormat::R16_TYPELESS:
        case RenderFormat::D16_UNORM:         return DXGI_FORMAT_D16_UNORM;
        default:                              return ConvertFormat(format);
        }
    }

    static DXGI_FORMAT ConvertRenderTargetViewFormat(RenderFormat format)
    {
        switch (format)
        {
        case RenderFormat::R32G32B32A32_TYPELESS: return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case RenderFormat::R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case RenderFormat::R32G32_TYPELESS:       return DXGI_FORMAT_R32G32_FLOAT;
        case RenderFormat::R8G8B8A8_TYPELESS:     return DXGI_FORMAT_R8G8B8A8_UNORM;
        case RenderFormat::R16G16_TYPELESS:       return DXGI_FORMAT_R16G16_FLOAT;
        case RenderFormat::R32_TYPELESS:          return DXGI_FORMAT_R32_FLOAT;
        case RenderFormat::R8G8_TYPELESS:         return DXGI_FORMAT_R8G8_UNORM;
        case RenderFormat::R16_TYPELESS:          return DXGI_FORMAT_R16_FLOAT;
        case RenderFormat::R8_TYPELESS:           return DXGI_FORMAT_R8_UNORM;
        default:                                  return ConvertFormat(format);
        }
    }

    // ---------------------------------------------------------------------
    // Buffers
    // ---------------------------------------------------------------------

    D3D11Buffer::D3D11Buffer(D3D11Device *device, const RenderBufferDesc &desc)
        : device(device)
        , heapType(desc.heapType)
    {
        this->size = desc.size;
        deviceAddress = reinterpret_cast<uint64_t>(this);

        // Upload buffers are used both for CPU-side texture/buffer staging
        // (with flags == NONE) and for sub-allocated constant+vertex+index ring
        // allocations. D3D11 forbids BindFlags == 0 on DYNAMIC buffers and also
        // forbids combining D3D11_BIND_CONSTANT_BUFFER with VERTEX/INDEX, so
        // upload buffers are backed by persistent CPU memory and uploaded into
        // dedicated D3D11 resources at copy/bind time.
        if (desc.heapType == RenderHeapType::UPLOAD)
        {
            cpuData.resize(std::max<size_t>(size_t(desc.size), 16));
            return;
        }

        D3D11_BUFFER_DESC bufferDesc = {};
        bufferDesc.ByteWidth = std::max<UINT>(UINT((desc.size + 15) & ~15ull), 16u);
        bufferDesc.MiscFlags = 0;

        if (desc.flags & RenderBufferFlag::STORAGE)
        {
            bufferDesc.MiscFlags |= D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            bufferDesc.StructureByteStride = 4;
        }

        if (desc.heapType == RenderHeapType::READBACK)
        {
            bufferDesc.Usage = D3D11_USAGE_STAGING;
            bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            bufferDesc.BindFlags = 0;
        }
        else
        {
            bufferDesc.Usage = D3D11_USAGE_DEFAULT;
            bufferDesc.CPUAccessFlags = 0;

            if (desc.flags & RenderBufferFlag::CONSTANT)
            {
                bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            }
            else
            {
                if (desc.flags & RenderBufferFlag::VERTEX)
                    bufferDesc.BindFlags |= D3D11_BIND_VERTEX_BUFFER;
                if (desc.flags & RenderBufferFlag::INDEX)
                    bufferDesc.BindFlags |= D3D11_BIND_INDEX_BUFFER;
                if (desc.flags & (RenderBufferFlag::STORAGE | RenderBufferFlag::FORMATTED | RenderBufferFlag::UNORDERED_ACCESS))
                    bufferDesc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
                if (desc.flags & RenderBufferFlag::UNORDERED_ACCESS)
                    bufferDesc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

                if (bufferDesc.BindFlags == 0)
                    bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            }
        }

        this->desc = bufferDesc;

        HRESULT hr = device->d3d->CreateBuffer(&bufferDesc, nullptr, d3d.GetAddressOf());
        assert(SUCCEEDED(hr));
    }

    D3D11Buffer::~D3D11Buffer()
    {
    }

    void *D3D11Buffer::map(uint32_t subresource, const RenderRange *readRange)
    {
        if (heapType == RenderHeapType::UPLOAD)
            return cpuData.data();

        if (d3d == nullptr || desc.Usage == D3D11_USAGE_DEFAULT)
            return nullptr;

        if (persistentlyMapped && mappedMemory != nullptr)
            return mappedMemory;

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        D3D11_MAP mapType = (desc.CPUAccessFlags & D3D11_CPU_ACCESS_WRITE) ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_READ;

        std::lock_guard lock(device->contextMutex);
        HRESULT hr = device->immediateContext->Map(d3d.Get(), subresource, mapType, 0, &mapped);
        if (FAILED(hr))
            return nullptr;

        mappedMemory = mapped.pData;
        return mappedMemory;
    }

    void D3D11Buffer::unmap(uint32_t subresource, const RenderRange *writtenRange)
    {
        if (heapType == RenderHeapType::UPLOAD)
            return;

        if (persistentlyMapped || mappedMemory == nullptr || d3d == nullptr)
            return;

        std::lock_guard lock(device->contextMutex);
        device->immediateContext->Unmap(d3d.Get(), subresource);
        mappedMemory = nullptr;
    }

    std::unique_ptr<RenderBufferFormattedView> D3D11Buffer::createBufferFormattedView(RenderFormat format)
    {
        auto view = std::make_unique<D3D11BufferFormattedView>();
        view->format = format;
        return view;
    }

    void D3D11Buffer::setName(const std::string &name)
    {
        if (d3d != nullptr)
            d3d->SetPrivateData(WKPDID_D3DDebugObjectName, UINT(name.size()), name.data());
    }

    uint64_t D3D11Buffer::getDeviceAddress() const
    {
        return deviceAddress;
    }

    // ---------------------------------------------------------------------
    // Textures
    // ---------------------------------------------------------------------

    D3D11Texture::D3D11Texture(D3D11Device *device, const RenderTextureDesc &inDesc)
        : device(device)
        , desc(inDesc)
    {
        DXGI_FORMAT resourceFormat = ConvertTextureResourceFormat(desc.format);
        DXGI_FORMAT srvFormat = ConvertShaderResourceViewFormat(desc.format);

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};

        if (desc.dimension == RenderTextureDimension::TEXTURE_3D)
        {
            D3D11_TEXTURE3D_DESC textureDesc = {};
            textureDesc.Width = desc.width;
            textureDesc.Height = desc.height;
            textureDesc.Depth = desc.depth != 0 ? desc.depth : 1;
            textureDesc.MipLevels = desc.mipLevels != 0 ? desc.mipLevels : 0;
            textureDesc.Format = resourceFormat;
            textureDesc.Usage = D3D11_USAGE_DEFAULT;
            textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (desc.flags & RenderTextureFlag::RENDER_TARGET)
                textureDesc.BindFlags |= D3D11_BIND_RENDER_TARGET;
            if (desc.flags & RenderTextureFlag::UNORDERED_ACCESS)
                textureDesc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

            Microsoft::WRL::ComPtr<ID3D11Texture3D> texture;
            HRESULT hr = device->d3d->CreateTexture3D(&textureDesc, nullptr, texture.GetAddressOf());
            assert(SUCCEEDED(hr));
            if (texture != nullptr)
            {
                D3D11_TEXTURE3D_DESC actualDesc = {};
                texture->GetDesc(&actualDesc);
                this->desc.mipLevels = actualDesc.MipLevels;
            }
            d3d = texture;

            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
            srvDesc.Texture3D.MostDetailedMip = 0;
            srvDesc.Texture3D.MipLevels = UINT(-1);
        }
        else if (desc.dimension == RenderTextureDimension::TEXTURE_1D)
        {
            D3D11_TEXTURE1D_DESC textureDesc = {};
            textureDesc.Width = desc.width;
            textureDesc.MipLevels = desc.mipLevels != 0 ? desc.mipLevels : 0;
            textureDesc.ArraySize = desc.arraySize != 0 ? desc.arraySize : 1;
            textureDesc.Format = resourceFormat;
            textureDesc.Usage = D3D11_USAGE_DEFAULT;
            textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (desc.flags & RenderTextureFlag::RENDER_TARGET)
                textureDesc.BindFlags |= D3D11_BIND_RENDER_TARGET;
            if (desc.flags & RenderTextureFlag::DEPTH_TARGET)
                textureDesc.BindFlags |= D3D11_BIND_DEPTH_STENCIL;
            if (desc.flags & RenderTextureFlag::UNORDERED_ACCESS)
                textureDesc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

            Microsoft::WRL::ComPtr<ID3D11Texture1D> texture;
            HRESULT hr = device->d3d->CreateTexture1D(&textureDesc, nullptr, texture.GetAddressOf());
            assert(SUCCEEDED(hr));
            if (texture != nullptr)
            {
                D3D11_TEXTURE1D_DESC actualDesc = {};
                texture->GetDesc(&actualDesc);
                this->desc.mipLevels = actualDesc.MipLevels;
            }
            d3d = texture;

            if (textureDesc.ArraySize > 1)
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY;
                srvDesc.Texture1DArray.MostDetailedMip = 0;
                srvDesc.Texture1DArray.MipLevels = UINT(-1);
                srvDesc.Texture1DArray.FirstArraySlice = 0;
                srvDesc.Texture1DArray.ArraySize = textureDesc.ArraySize;
            }
            else
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1D;
                srvDesc.Texture1D.MostDetailedMip = 0;
                srvDesc.Texture1D.MipLevels = UINT(-1);
            }
        }
        else
        {
            UINT sampleCount = desc.multisampling.sampleCount != 0 ? desc.multisampling.sampleCount : 1;
            bool isMultisampled = sampleCount > 1;

            D3D11_TEXTURE2D_DESC textureDesc = {};
            textureDesc.Width = desc.width;
            textureDesc.Height = desc.height;
            textureDesc.MipLevels = isMultisampled ? 1 : (desc.mipLevels != 0 ? desc.mipLevels : 0);
            textureDesc.ArraySize = desc.arraySize != 0 ? desc.arraySize : 1;
            textureDesc.Format = resourceFormat;
            textureDesc.SampleDesc.Count = sampleCount;
            textureDesc.SampleDesc.Quality = 0;
            textureDesc.Usage = D3D11_USAGE_DEFAULT;
            textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (desc.flags & RenderTextureFlag::RENDER_TARGET)
                textureDesc.BindFlags |= D3D11_BIND_RENDER_TARGET;
            if (desc.flags & RenderTextureFlag::DEPTH_TARGET)
                textureDesc.BindFlags |= D3D11_BIND_DEPTH_STENCIL;
            if (desc.flags & RenderTextureFlag::UNORDERED_ACCESS)
                textureDesc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
            if (desc.flags & RenderTextureFlag::CUBE)
                textureDesc.MiscFlags |= D3D11_RESOURCE_MISC_TEXTURECUBE;

            Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            HRESULT hr = device->d3d->CreateTexture2D(&textureDesc, nullptr, texture.GetAddressOf());
            assert(SUCCEEDED(hr));
            if (texture != nullptr)
            {
                D3D11_TEXTURE2D_DESC actualDesc = {};
                texture->GetDesc(&actualDesc);
                this->desc.mipLevels = actualDesc.MipLevels;
            }
            d3d = texture;

            bool isCube = (desc.flags & RenderTextureFlag::CUBE) != 0;

            if (isCube)
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
                srvDesc.TextureCube.MostDetailedMip = 0;
                srvDesc.TextureCube.MipLevels = UINT(-1);
            }
            else if (isMultisampled)
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
            }
            else if (textureDesc.ArraySize > 1)
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                srvDesc.Texture2DArray.MostDetailedMip = 0;
                srvDesc.Texture2DArray.MipLevels = UINT(-1);
                srvDesc.Texture2DArray.FirstArraySlice = 0;
                srvDesc.Texture2DArray.ArraySize = textureDesc.ArraySize;
            }
            else
            {
                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                srvDesc.Texture2D.MostDetailedMip = 0;
                srvDesc.Texture2D.MipLevels = UINT(-1);
            }
        }

        srvDesc.Format = srvFormat;

        if (d3d != nullptr && srvDesc.ViewDimension != D3D11_SRV_DIMENSION_UNKNOWN && srvDesc.Format != DXGI_FORMAT_UNKNOWN)
        {
            HRESULT hr = device->d3d->CreateShaderResourceView(d3d.Get(), &srvDesc, defaultSrv.GetAddressOf());
            assert(SUCCEEDED(hr));
        }
    }

    D3D11Texture::D3D11Texture(D3D11Device *device, Microsoft::WRL::ComPtr<ID3D11Resource> resource, const RenderTextureDesc &desc)
        : device(device)
        , d3d(resource)
        , desc(desc)
    {
        if (this->desc.mipLevels == 0)
            this->desc.mipLevels = 1;
    }

    void D3D11Texture::EnsureDefaultView()
    {
        if (defaultView != nullptr)
            return;

        RenderTextureViewDesc viewDesc;
        viewDesc.format = desc.format;
        viewDesc.dimension = desc.dimension == RenderTextureDimension::TEXTURE_3D ? RenderTextureViewDimension::TEXTURE_3D : RenderTextureViewDimension::TEXTURE_2D;
        if (desc.flags & RenderTextureFlag::CUBE)
            viewDesc.dimension = RenderTextureViewDimension::TEXTURE_CUBE;

        defaultView = std::unique_ptr<D3D11TextureView>(static_cast<D3D11TextureView *>(createTextureView(viewDesc).release()));
        if (defaultView != nullptr && defaultView->srv != nullptr)
            defaultSrv = defaultView->srv;
    }

    D3D11Texture::~D3D11Texture()
    {
    }

    std::unique_ptr<RenderTextureView> D3D11Texture::createTextureView(const RenderTextureViewDesc &viewDesc) const
    {
        auto view = std::make_unique<D3D11TextureView>();
        view->resource = d3d.Get();
        view->dimension = viewDesc.dimension;
        view->width = desc.width;
        view->height = desc.height;

        if (d3d == nullptr)
            return view;

        RenderFormat effectiveFormat = viewDesc.format != RenderFormat::UNKNOWN ? viewDesc.format : desc.format;
        DXGI_FORMAT srvFormat = ConvertShaderResourceViewFormat(effectiveFormat);
        DXGI_FORMAT rtvFormat = ConvertRenderTargetViewFormat(effectiveFormat);
        DXGI_FORMAT dsvFormat = ConvertDepthStencilViewFormat(effectiveFormat);

        UINT mipSlice = viewDesc.mipSlice;
        UINT mipLevels = (viewDesc.mipLevels == 0 || viewDesc.mipLevels == UINT32_MAX) ? UINT(-1) : viewDesc.mipLevels;
        UINT arrayIndex = viewDesc.arrayIndex;
        UINT arraySize = (viewDesc.arraySize == 0 || viewDesc.arraySize == UINT32_MAX)
            ? (desc.arraySize > arrayIndex ? (desc.arraySize - arrayIndex) : 1u)
            : viewDesc.arraySize;

        // NOTE: component swizzles are not supported on D3D11 and are
        // approximated with the native format (experimental limitation).

        bool isDepth = (desc.flags & RenderTextureFlag::DEPTH_TARGET) != 0 ||
            desc.format == RenderFormat::D32_FLOAT || desc.format == RenderFormat::D32_FLOAT_S8_UINT || desc.format == RenderFormat::D16_UNORM;

        if (isDepth)
        {
            D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
            dsvDesc.Format = dsvFormat;

            if (desc.multisampling.sampleCount > 1)
            {
                dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
            }
            else
            {
                dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                dsvDesc.Texture2D.MipSlice = mipSlice;
            }

            device->d3d->CreateDepthStencilView(d3d.Get(), &dsvDesc, view->dsv.GetAddressOf());

            dsvDesc.Flags = D3D11_DSV_READ_ONLY_DEPTH;
            if (dsvFormat == DXGI_FORMAT_D32_FLOAT_S8X24_UINT)
                dsvDesc.Flags |= D3D11_DSV_READ_ONLY_STENCIL;
            device->d3d->CreateDepthStencilView(d3d.Get(), &dsvDesc, view->readOnlyDsv.GetAddressOf());

            // Depth textures are also sampled (e.g. MSAA depth resolve & depth copy shaders).
            if (srvFormat != DXGI_FORMAT_UNKNOWN)
            {
                D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
                srvDesc.Format = srvFormat;
                if (desc.multisampling.sampleCount > 1)
                {
                    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
                }
                else
                {
                    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                    srvDesc.Texture2D.MostDetailedMip = mipSlice;
                    srvDesc.Texture2D.MipLevels = mipLevels;
                }
                device->d3d->CreateShaderResourceView(d3d.Get(), &srvDesc, view->srv.GetAddressOf());
            }
        }
        else
        {
            bool createSrv = true;
            // Back buffers created with DXGI_USAGE_RENDER_TARGET_OUTPUT only
            // do not always carry D3D11_BIND_SHADER_RESOURCE.
            if (desc.dimension == RenderTextureDimension::TEXTURE_2D)
            {
                Microsoft::WRL::ComPtr<ID3D11Texture2D> tex2D;
                if (SUCCEEDED(d3d.As(&tex2D)))
                {
                    D3D11_TEXTURE2D_DESC tex2DDesc = {};
                    tex2D->GetDesc(&tex2DDesc);
                    createSrv = (tex2DDesc.BindFlags & D3D11_BIND_SHADER_RESOURCE) != 0;
                }
            }

            if (createSrv && srvFormat != DXGI_FORMAT_UNKNOWN)
            {
                D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
                srvDesc.Format = srvFormat;

                switch (viewDesc.dimension)
                {
                case RenderTextureViewDimension::TEXTURE_3D:
                    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
                    srvDesc.Texture3D.MostDetailedMip = mipSlice;
                    srvDesc.Texture3D.MipLevels = mipLevels;
                    break;

                case RenderTextureViewDimension::TEXTURE_CUBE:
                    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
                    srvDesc.TextureCube.MostDetailedMip = mipSlice;
                    srvDesc.TextureCube.MipLevels = mipLevels;
                    break;

                case RenderTextureViewDimension::TEXTURE_1D:
                    if (desc.arraySize > 1)
                    {
                        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY;
                        srvDesc.Texture1DArray.MostDetailedMip = mipSlice;
                        srvDesc.Texture1DArray.MipLevels = mipLevels;
                        srvDesc.Texture1DArray.FirstArraySlice = arrayIndex;
                        srvDesc.Texture1DArray.ArraySize = arraySize;
                    }
                    else
                    {
                        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1D;
                        srvDesc.Texture1D.MostDetailedMip = mipSlice;
                        srvDesc.Texture1D.MipLevels = mipLevels;
                    }
                    break;

                default:
                    if (desc.multisampling.sampleCount > 1)
                    {
                        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
                    }
                    else if (desc.arraySize > 1)
                    {
                        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                        srvDesc.Texture2DArray.MostDetailedMip = mipSlice;
                        srvDesc.Texture2DArray.MipLevels = mipLevels;
                        srvDesc.Texture2DArray.FirstArraySlice = arrayIndex;
                        srvDesc.Texture2DArray.ArraySize = arraySize;
                    }
                    else
                    {
                        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                        srvDesc.Texture2D.MostDetailedMip = mipSlice;
                        srvDesc.Texture2D.MipLevels = mipLevels;
                    }
                    break;
                }

                device->d3d->CreateShaderResourceView(d3d.Get(), &srvDesc, view->srv.GetAddressOf());
            }
        }

        if (desc.flags & RenderTextureFlag::RENDER_TARGET)
        {
            D3D11_RENDER_TARGET_VIEW_DESC rtvDesc = {};
            rtvDesc.Format = rtvFormat;
            if (desc.multisampling.sampleCount > 1)
            {
                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
            }
            else if (desc.arraySize > 1)
            {
                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                rtvDesc.Texture2DArray.MipSlice = mipSlice;
                rtvDesc.Texture2DArray.FirstArraySlice = arrayIndex;
                rtvDesc.Texture2DArray.ArraySize = arraySize;
            }
            else
            {
                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                rtvDesc.Texture2D.MipSlice = mipSlice;
            }
            device->d3d->CreateRenderTargetView(d3d.Get(), &rtvDesc, view->rtv.GetAddressOf());
        }

        if (desc.flags & RenderTextureFlag::UNORDERED_ACCESS)
        {
            D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
            uavDesc.Format = rtvFormat;
            uavDesc.ViewDimension = desc.dimension == RenderTextureDimension::TEXTURE_3D ? D3D11_UAV_DIMENSION_TEXTURE3D : D3D11_UAV_DIMENSION_TEXTURE2D;
            uavDesc.Texture2D.MipSlice = mipSlice;
            device->d3d->CreateUnorderedAccessView(d3d.Get(), &uavDesc, view->uav.GetAddressOf());
        }

        return view;
    }

    void D3D11Texture::setName(const std::string &name)
    {
        if (d3d != nullptr)
            d3d->SetPrivateData(WKPDID_D3DDebugObjectName, UINT(name.size()), name.data());
    }

    // ---------------------------------------------------------------------
    // Shaders
    // ---------------------------------------------------------------------

    void D3D11Shader::setName(const std::string &name)
    {
    }

    // ---------------------------------------------------------------------
    // Descriptor sets
    // ---------------------------------------------------------------------

    D3D11DescriptorSet::D3D11DescriptorSet(D3D11Device *device, const RenderDescriptorSetDesc &desc)
        : device(device)
    {
        uint32_t slotCount = 0;
        for (uint32_t i = 0; i < desc.descriptorRangesCount; i++)
        {
            ranges.push_back(desc.descriptorRanges[i]);
            slotCount += desc.descriptorRanges[i].count;
            if (desc.descriptorRanges[i].type == RenderDescriptorRangeType::SAMPLER)
                isSamplerSet = true;
        }

        if (desc.lastRangeIsBoundless && desc.boundlessRangeSize > slotCount)
            slotCount = desc.boundlessRangeSize;

        slots.resize(slotCount);

        uint32_t slotIndex = 0;
        for (uint32_t i = 0; i < desc.descriptorRangesCount; i++)
        {
            for (uint32_t j = 0; j < desc.descriptorRanges[i].count; j++)
                slots[slotIndex++].type = desc.descriptorRanges[i].type;
        }

        for (; slotIndex < slotCount; slotIndex++)
            slots[slotIndex].type = desc.descriptorRangesCount != 0 ? desc.descriptorRanges[desc.descriptorRangesCount - 1].type : RenderDescriptorRangeType::TEXTURE;
    }

    D3D11DescriptorSet::~D3D11DescriptorSet()
    {
    }

    void D3D11DescriptorSet::setBuffer(uint32_t descriptorIndex, const RenderBuffer *buffer, uint64_t bufferSize, const RenderBufferStructuredView *bufferStructuredView, const RenderBufferFormattedView *bufferFormattedView)
    {
        if (descriptorIndex >= slots.size())
            slots.resize(descriptorIndex + 1);

        auto &slot = slots[descriptorIndex];
        slot.buffer = static_cast<const D3D11Buffer *>(buffer);
        slot.bufferSize = bufferSize != 0 ? bufferSize : (buffer != nullptr ? static_cast<const D3D11Buffer *>(buffer)->size : 0);
        slot.hasStructuredView = bufferStructuredView != nullptr;
        if (bufferStructuredView != nullptr)
            slot.structuredView = *bufferStructuredView;
        slot.formattedViewFormat = bufferFormattedView != nullptr ? static_cast<const D3D11BufferFormattedView *>(bufferFormattedView)->format : RenderFormat::UNKNOWN;
        slot.texture = nullptr;
        slot.textureView = nullptr;
        ++version;
    }

    void D3D11DescriptorSet::setTexture(uint32_t descriptorIndex, const RenderTexture *texture, RenderTextureLayout textureLayout, const RenderTextureView *textureView)
    {
        if (descriptorIndex >= slots.size())
            slots.resize(descriptorIndex + 1);

        auto &slot = slots[descriptorIndex];
        slot.texture = static_cast<const D3D11Texture *>(texture);
        slot.textureView = static_cast<const D3D11TextureView *>(textureView);
        slot.textureLayout = textureLayout;
        slot.buffer = nullptr;
        ++version;
    }

    void D3D11DescriptorSet::setSampler(uint32_t descriptorIndex, const RenderSampler *sampler)
    {
        if (descriptorIndex >= slots.size())
            slots.resize(descriptorIndex + 1);

        slots[descriptorIndex].sampler = static_cast<const D3D11Sampler *>(sampler);
        ++version;
    }

    void D3D11DescriptorSet::setAccelerationStructure(uint32_t descriptorIndex, const RenderAccelerationStructure *accelerationStructure)
    {
        // Ray tracing is not supported on the D3D11 backend.
    }

    // ---------------------------------------------------------------------
    // Pipelines
    // ---------------------------------------------------------------------

    void D3D11Pipeline::setName(const std::string &name)
    {
    }

    RenderPipelineProgram D3D11Pipeline::getProgram(const std::string &name) const
    {
        return RenderPipelineProgram(0);
    }

    // ---------------------------------------------------------------------
    // Framebuffers
    // ---------------------------------------------------------------------

    uint32_t D3D11Framebuffer::getWidth() const
    {
        return width;
    }

    uint32_t D3D11Framebuffer::getHeight() const
    {
        return height;
    }

    // ---------------------------------------------------------------------
    // Command list
    // ---------------------------------------------------------------------

    D3D11CommandList::D3D11CommandList(D3D11Device *device, D3D11CommandQueue *queue)
        : device(device)
        , queue(queue)
    {
    }

    D3D11CommandList::~D3D11CommandList()
    {
    }

    void D3D11CommandList::begin()
    {
        recording = true;
        boundPipeline = nullptr;
        boundPipelineLayout = nullptr;
        memset(boundDescriptorSets, 0, sizeof(boundDescriptorSets));
        boundDescriptorSetCount = 0;
        for (auto &root : boundRootDescriptors)
            root = {};
        for (auto &push : boundPushConstants)
            push = {};
        boundFramebuffer = nullptr;
        boundViewportCount = 0;
        boundScissorCount = 0;
        depthBiasDirty = false;
        dynamicRasterizerState.Reset();
    }

    void D3D11CommandList::end()
    {
        recording = false;
    }

    void D3D11CommandList::barriers(RenderBarrierStages stages, const RenderBufferBarrier *bufferBarriers, uint32_t bufferBarriersCount, const RenderTextureBarrier *textureBarriers, uint32_t textureBarriersCount)
    {
        // D3D11 tracks hazards internally. UAV/constant writes from mapped
        // upload memory are visible in submission order.
    }

    void D3D11CommandList::applyPipelineState()
    {
        auto context = device->immediateContext.Get();
        auto pipeline = boundPipeline;
        if (pipeline == nullptr)
            return;

        if (device->appliedPipeline != pipeline)
        {
            context->VSSetShader(pipeline->vertexShader.Get(), nullptr, 0);
            context->PSSetShader(pipeline->pixelShader.Get(), nullptr, 0);
            context->GSSetShader(pipeline->geometryShader.Get(), nullptr, 0);
            context->IASetInputLayout(pipeline->inputLayout.Get());
            context->IASetPrimitiveTopology(ConvertTopology(pipeline->primitiveTopology));

            if (pipeline->blendState != nullptr)
            {
                const float blendFactor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                context->OMSetBlendState(pipeline->blendState.Get(), blendFactor, 0xFFFFFFFF);
            }

            if (pipeline->depthStencilState != nullptr)
                context->OMSetDepthStencilState(pipeline->depthStencilState.Get(), 0);

            device->appliedPipeline = pipeline;
            device->appliedRasterizerState = nullptr;
        }

        if (depthBiasDirty && pipeline->rasterizerState != nullptr)
        {
            D3D11_RASTERIZER_DESC rsDesc = {};
            pipeline->rasterizerState->GetDesc(&rsDesc);
            rsDesc.DepthBias = INT(depthBias);
            rsDesc.DepthBiasClamp = depthBiasClamp;
            rsDesc.SlopeScaledDepthBias = slopeScaledDepthBias;

            dynamicRasterizerState.Reset();
            if (SUCCEEDED(device->d3d->CreateRasterizerState(&rsDesc, dynamicRasterizerState.GetAddressOf())))
            {
                context->RSSetState(dynamicRasterizerState.Get());
                device->appliedRasterizerState = dynamicRasterizerState.Get();
            }
            depthBiasDirty = false;
        }
        else if (device->appliedRasterizerState != pipeline->rasterizerState.Get())
        {
            context->RSSetState(pipeline->rasterizerState.Get());
            device->appliedRasterizerState = pipeline->rasterizerState.Get();
        }
    }

    void D3D11CommandList::applyBindings(bool compute)
    {
        auto context = device->immediateContext.Get();

        // Descriptor sets are mapped to the flattened register windows:
        // texture sets at setIndex 0/1/2 -> t0/t16/t32, and sampler sets
        // (detected via isSamplerSet regardless of setIndex, e.g. ImGui at 1
        // or guest shaders at 3) -> s0..s15.
        for (uint32_t setIndex = 0; setIndex < boundDescriptorSetCount; setIndex++)
        {
            const D3D11DescriptorSet *set = boundDescriptorSets[setIndex];
            if (set == nullptr)
                continue;

            uint64_t currentVersion = set->version.load(std::memory_order_relaxed);

            if (set->isSamplerSet)
            {
                if (device->appliedSamplerSet == set && device->appliedSamplerSetVersion == currentVersion)
                    continue;

                device->appliedSamplerSet = set;
                device->appliedSamplerSetVersion = currentVersion;

                ID3D11SamplerState *samplers[D3D11_MAX_SAMPLER_SLOTS];
                for (uint32_t slot = 0; slot < D3D11_MAX_SAMPLER_SLOTS; slot++)
                {
                    ID3D11SamplerState *sampler = device->GetDummySampler();
                    if (slot < set->slots.size() && set->slots[slot].sampler != nullptr)
                        sampler = const_cast<D3D11Sampler *>(set->slots[slot].sampler)->d3d.Get();
                    samplers[slot] = sampler;
                }

                if (compute)
                {
                    context->CSSetSamplers(0, D3D11_MAX_SAMPLER_SLOTS, samplers);
                }
                else
                {
                    context->VSSetSamplers(0, D3D11_MAX_SAMPLER_SLOTS, samplers);
                    context->PSSetSamplers(0, D3D11_MAX_SAMPLER_SLOTS, samplers);
                }
            }
            else if (setIndex < D3D11_TEXTURE_WINDOW_COUNT)
            {
                if (device->appliedDescriptorSetVersions[setIndex] == currentVersion && device->appliedDescriptorSets[setIndex] == set)
                    continue;

                device->appliedDescriptorSetVersions[setIndex] = currentVersion;
                device->appliedDescriptorSets[setIndex] = set;

                uint32_t baseRegister = setIndex * D3D11_TEXTURE_WINDOW_STRIDE;
                ID3D11ShaderResourceView *srvs[D3D11_MAX_TEXTURE_SLOTS];

                for (uint32_t slot = 0; slot < D3D11_MAX_TEXTURE_SLOTS; slot++)
                {
                    ID3D11ShaderResourceView *srv = device->GetDummySrv(setIndex);

                    if (slot < set->slots.size())
                    {
                        const auto &slotData = set->slots[slot];
                        if (slotData.texture != nullptr)
                        {
                            const D3D11TextureView *view = slotData.textureView;
                            if (view == nullptr)
                            {
                                const_cast<D3D11Texture *>(slotData.texture)->EnsureDefaultView();
                                if (slotData.texture->defaultSrv != nullptr)
                                    srv = slotData.texture->defaultSrv.Get();
                            }
                            else if (view->srv != nullptr)
                            {
                                srv = view->srv.Get();
                            }
                        }
                        else if (slotData.buffer != nullptr && slotData.buffer->d3d != nullptr)
                        {
                            if (setIndex == D3D11_TEXTURE_WINDOW_2D)
                            {
                                device->EnsureBufferSrv(slotData);
                                if (slotData.buffer->defaultSrv != nullptr)
                                    srv = slotData.buffer->defaultSrv.Get();
                            }
                        }
                    }

                    srvs[slot] = srv;
                }

                if (compute)
                {
                    context->CSSetShaderResources(baseRegister, D3D11_MAX_TEXTURE_SLOTS, srvs);
                }
                else
                {
                    context->VSSetShaderResources(baseRegister, D3D11_MAX_TEXTURE_SLOTS, srvs);
                    context->PSSetShaderResources(baseRegister, D3D11_MAX_TEXTURE_SLOTS, srvs);
                }
            }
        }

        // Root descriptors replace D3D12 raw-address constant buffers using
        // dedicated 4 KB dynamic constant buffers compatible with all D3D11.0+
        // drivers without *SetConstantBuffers1 alignment/usage hazards.
        for (uint32_t rootIndex = 0; rootIndex < 4; rootIndex++)
        {
            auto &rootBinding = boundRootDescriptors[rootIndex];
            if (!rootBinding.valid || !rootBinding.dirty || rootBinding.reference.ref == nullptr)
                continue;

            const auto *buffer = static_cast<const D3D11Buffer *>(rootBinding.reference.ref);
            ID3D11Buffer *cb = nullptr;

            if (!buffer->cpuData.empty() && rootBinding.reference.offset < buffer->cpuData.size())
            {
                cb = device->EnsureRootConstantBuffer(rootIndex);
                if (cb != nullptr)
                {
                    D3D11_MAPPED_SUBRESOURCE mapped = {};
                    if (SUCCEEDED(context->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                    {
                        size_t available = std::min<size_t>(buffer->cpuData.size() - size_t(rootBinding.reference.offset), 4096u);
                        memcpy(mapped.pData, buffer->cpuData.data() + rootBinding.reference.offset, available);
                        if (available < 4096u)
                            memset(static_cast<uint8_t *>(mapped.pData) + available, 0, 4096u - available);
                        context->Unmap(cb, 0);
                    }
                }
            }
            else if (buffer->d3d != nullptr && rootBinding.reference.offset == 0)
            {
                cb = buffer->d3d.Get();
            }

            if (cb != nullptr)
            {
                switch (rootIndex)
                {
                case D3D11_REGISTER_VERTEX_CONSTANTS:
                    context->VSSetConstantBuffers(0, 1, &cb);
                    break;

                case D3D11_REGISTER_PIXEL_CONSTANTS:
                    context->PSSetConstantBuffers(1, 1, &cb);
                    break;

                case D3D11_REGISTER_SHARED_CONSTANTS:
                    context->VSSetConstantBuffers(2, 1, &cb);
                    context->PSSetConstantBuffers(2, 1, &cb);
                    break;

                default:
                    break;
                }
            }

            rootBinding.dirty = false;
        }

        // Push constants are emulated with a small dynamic constant buffer
        // bound to the register the pipeline layout requests.
        for (uint32_t rangeIndex = 0; rangeIndex < 4; rangeIndex++)
        {
            auto &pushState = boundPushConstants[rangeIndex];
            if (!pushState.dirty || boundPipelineLayout == nullptr || rangeIndex >= boundPipelineLayout->pushConstantRanges.size())
                continue;

            const auto &range = boundPipelineLayout->pushConstantRanges[rangeIndex];
            uint32_t registerIndex = range.binding;

            device->EnsurePushConstantBuffer();

            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (SUCCEEDED(context->Map(device->pushConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            {
                memcpy(mapped.pData, pushState.data, sizeof(pushState.data));
                context->Unmap(device->pushConstantBuffer.Get(), 0);
            }

            ID3D11Buffer *cb = device->pushConstantBuffer.Get();

            if (range.stageFlags & RenderShaderStageFlag::VERTEX)
                context->VSSetConstantBuffers(registerIndex, 1, &cb);
            if (range.stageFlags & RenderShaderStageFlag::PIXEL)
                context->PSSetConstantBuffers(registerIndex, 1, &cb);
            if (range.stageFlags & RenderShaderStageFlag::COMPUTE)
                context->CSSetConstantBuffers(registerIndex, 1, &cb);
            if (range.stageFlags & RenderShaderStageFlag::GEOMETRY)
                context->GSSetConstantBuffers(registerIndex, 1, &cb);

            pushState.dirty = false;

            if (registerIndex < 4 && boundRootDescriptors[registerIndex].valid)
                boundRootDescriptors[registerIndex].dirty = true;
        }
    }

    void D3D11CommandList::dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ)
    {
        std::lock_guard lock(device->contextMutex);

        if (boundPipeline == nullptr || boundPipeline->computeShader == nullptr)
            return;

        applyBindings(true);
        device->immediateContext->Dispatch(threadGroupCountX, threadGroupCountY, threadGroupCountZ);
    }

    void D3D11CommandList::traceRays(uint32_t width, uint32_t height, uint32_t depth, RenderBufferReference shaderBindingTable, const RenderShaderBindingGroupsInfo &shaderBindingGroupsInfo)
    {
        // Ray tracing is not supported on the D3D11 backend.
    }

    void D3D11CommandList::drawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation)
    {
        std::lock_guard lock(device->contextMutex);

        applyPipelineState();
        applyBindings(false);
        device->immediateContext->DrawInstanced(vertexCountPerInstance, instanceCount, startVertexLocation, startInstanceLocation);
    }

    void D3D11CommandList::drawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation)
    {
        std::lock_guard lock(device->contextMutex);

        applyPipelineState();
        applyBindings(false);
        device->immediateContext->DrawIndexedInstanced(indexCountPerInstance, instanceCount, startIndexLocation, baseVertexLocation, startInstanceLocation);
    }

    void D3D11CommandList::setPipeline(const RenderPipeline *pipeline)
    {
        boundPipeline = static_cast<const D3D11Pipeline *>(pipeline);
    }

    void D3D11CommandList::setComputePipelineLayout(const RenderPipelineLayout *pipelineLayout)
    {
        boundPipelineLayout = static_cast<const D3D11PipelineLayout *>(pipelineLayout);
    }

    void D3D11CommandList::setComputePushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size)
    {
        if (rangeIndex < 4 && data != nullptr)
        {
            auto &pushState = boundPushConstants[rangeIndex];

            if (size == 0)
            {
                size = uint32_t(sizeof(pushState.data)) - offset;
                if (boundPipelineLayout != nullptr && rangeIndex < boundPipelineLayout->pushConstantRanges.size())
                    size = std::min(size, boundPipelineLayout->pushConstantRanges[rangeIndex].size - offset);
            }

            if (offset + size > sizeof(pushState.data))
                size = uint32_t(sizeof(pushState.data)) - offset;

            memcpy(pushState.data + offset, data, size);
            pushState.dirty = true;
        }
    }

    void D3D11CommandList::setComputeDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex)
    {
        if (setIndex < 8)
        {
            boundDescriptorSets[setIndex] = static_cast<D3D11DescriptorSet *>(descriptorSet);
            boundDescriptorSetCount = std::max(boundDescriptorSetCount, setIndex + 1);
        }
    }

    void D3D11CommandList::setGraphicsPipelineLayout(const RenderPipelineLayout *pipelineLayout)
    {
        boundPipelineLayout = static_cast<const D3D11PipelineLayout *>(pipelineLayout);
    }

    void D3D11CommandList::setGraphicsPushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size)
    {
        if (rangeIndex < 4 && data != nullptr)
        {
            auto &pushState = boundPushConstants[rangeIndex];

            if (size == 0)
            {
                size = uint32_t(sizeof(pushState.data)) - offset;
                if (boundPipelineLayout != nullptr && rangeIndex < boundPipelineLayout->pushConstantRanges.size())
                    size = std::min(size, boundPipelineLayout->pushConstantRanges[rangeIndex].size - offset);
            }

            if (offset + size > sizeof(pushState.data))
                size = uint32_t(sizeof(pushState.data)) - offset;

            memcpy(pushState.data + offset, data, size);
            pushState.dirty = true;
        }
    }

    void D3D11CommandList::setGraphicsDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex)
    {
        if (setIndex < 8)
        {
            boundDescriptorSets[setIndex] = static_cast<D3D11DescriptorSet *>(descriptorSet);
            boundDescriptorSetCount = std::max(boundDescriptorSetCount, setIndex + 1);
        }
    }

    void D3D11CommandList::setGraphicsRootDescriptor(RenderBufferReference bufferReference, uint32_t rootDescriptorIndex)
    {
        if (rootDescriptorIndex < 4)
        {
            boundRootDescriptors[rootDescriptorIndex].reference = bufferReference;
            boundRootDescriptors[rootDescriptorIndex].valid = true;
            boundRootDescriptors[rootDescriptorIndex].dirty = true;
        }
    }

    void D3D11CommandList::setRaytracingPipelineLayout(const RenderPipelineLayout *pipelineLayout)
    {
    }

    void D3D11CommandList::setRaytracingPushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size)
    {
    }

    void D3D11CommandList::setRaytracingDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex)
    {
    }

    void D3D11CommandList::setIndexBuffer(const RenderIndexBufferView *view)
    {
        std::lock_guard lock(device->contextMutex);

        if (view == nullptr || view->buffer.ref == nullptr)
        {
            device->immediateContext->IASetIndexBuffer(nullptr, DXGI_FORMAT_R16_UINT, 0);
            return;
        }

        const auto *srcBuffer = static_cast<const D3D11Buffer *>(view->buffer.ref);
        DXGI_FORMAT format = ConvertFormat(view->format);

        if (!srcBuffer->cpuData.empty())
        {
            if (view->buffer.offset >= srcBuffer->cpuData.size())
                return;

            uint64_t byteSize = view->size != 0
                ? std::min<uint64_t>(view->size, srcBuffer->cpuData.size() - view->buffer.offset)
                : (srcBuffer->cpuData.size() - view->buffer.offset);

            ID3D11Buffer *ib = device->UploadDynamicIndexSlice(srcBuffer->cpuData.data() + view->buffer.offset, byteSize);
            device->immediateContext->IASetIndexBuffer(ib, format, 0);
            return;
        }

        device->immediateContext->IASetIndexBuffer(srcBuffer->d3d.Get(), format, UINT(view->buffer.offset));
    }

    void D3D11CommandList::setVertexBuffers(uint32_t startSlot, const RenderVertexBufferView *views, uint32_t viewCount, const RenderInputSlot *inputSlots)
    {
        std::lock_guard lock(device->contextMutex);

        for (uint32_t i = 0; i < viewCount; i++)
        {
            uint32_t slot = startSlot + i;
            if (slot >= 16)
                break;

            ID3D11Buffer *d3dBuffer = nullptr;
            UINT stride = inputSlots != nullptr ? inputSlots[i].stride : 0;
            UINT offset = 0;

            if (views[i].buffer.ref != nullptr)
            {
                const auto *srcBuffer = static_cast<const D3D11Buffer *>(views[i].buffer.ref);
                if (!srcBuffer->cpuData.empty())
                {
                    if (views[i].buffer.offset < srcBuffer->cpuData.size())
                    {
                        uint64_t byteSize = views[i].size != 0
                            ? std::min<uint64_t>(views[i].size, srcBuffer->cpuData.size() - views[i].buffer.offset)
                            : (srcBuffer->cpuData.size() - views[i].buffer.offset);
                        d3dBuffer = device->UploadDynamicVertexSlice(slot, srcBuffer->cpuData.data() + views[i].buffer.offset, byteSize);
                        offset = 0;
                    }
                }
                else
                {
                    d3dBuffer = srcBuffer->d3d.Get();
                    offset = UINT(views[i].buffer.offset);
                }
            }

            device->immediateContext->IASetVertexBuffers(slot, 1, &d3dBuffer, &stride, &offset);
        }
    }

    void D3D11CommandList::setViewports(const RenderViewport *viewports, uint32_t count)
    {
        std::lock_guard lock(device->contextMutex);

        count = std::min(count, uint32_t(std::size(boundViewports)));
        for (uint32_t i = 0; i < count; i++)
        {
            boundViewports[i].TopLeftX = viewports[i].x;
            boundViewports[i].TopLeftY = viewports[i].y;
            boundViewports[i].Width = viewports[i].width;
            boundViewports[i].Height = viewports[i].height;
            boundViewports[i].MinDepth = viewports[i].minDepth;
            boundViewports[i].MaxDepth = viewports[i].maxDepth;
        }

        boundViewportCount = count;
        device->immediateContext->RSSetViewports(count, boundViewports);
    }

    void D3D11CommandList::setScissors(const RenderRect *scissorRects, uint32_t count)
    {
        std::lock_guard lock(device->contextMutex);

        count = std::min(count, uint32_t(std::size(boundScissors)));
        for (uint32_t i = 0; i < count; i++)
        {
            boundScissors[i].left = scissorRects[i].left;
            boundScissors[i].top = scissorRects[i].top;
            boundScissors[i].right = scissorRects[i].right;
            boundScissors[i].bottom = scissorRects[i].bottom;
        }

        boundScissorCount = count;
        device->immediateContext->RSSetScissorRects(count, boundScissors);
    }

    void D3D11CommandList::setFramebuffer(const RenderFramebuffer *framebuffer)
    {
        std::lock_guard lock(device->contextMutex);

        boundFramebuffer = static_cast<const D3D11Framebuffer *>(framebuffer);

        // Force texture windows to re-bind before the next draw in case D3D11
        // automatically unbinds an SRV that aliases a newly bound RTV/DSV.
        for (uint32_t w = 0; w < D3D11_TEXTURE_WINDOW_COUNT; w++)
            device->appliedDescriptorSetVersions[w] = 0;

        if (boundFramebuffer == nullptr)
        {
            device->immediateContext->OMSetRenderTargets(0, nullptr, nullptr);
            return;
        }

        ID3D11RenderTargetView *rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        uint32_t rtvCount = std::min(uint32_t(boundFramebuffer->colorAttachmentViews.size()), uint32_t(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT));

        for (uint32_t i = 0; i < rtvCount; i++)
        {
            const D3D11TextureView *view = boundFramebuffer->colorAttachmentViews[i];
            if (view != nullptr)
                rtvs[i] = view->rtv.Get();
        }

        ID3D11DepthStencilView *dsv = nullptr;
        if (boundFramebuffer->depthAttachmentView != nullptr)
        {
            if (boundFramebuffer->depthAttachmentReadOnly && boundFramebuffer->depthAttachmentView->readOnlyDsv != nullptr)
                dsv = boundFramebuffer->depthAttachmentView->readOnlyDsv.Get();
            else
                dsv = boundFramebuffer->depthAttachmentView->dsv.Get();
        }

        device->immediateContext->OMSetRenderTargets(rtvCount, rtvs, dsv);
    }

    void D3D11CommandList::setDepthBias(float depthBias, float depthBiasClamp, float slopeScaledDepthBias)
    {
        this->depthBias = depthBias;
        this->depthBiasClamp = depthBiasClamp;
        this->slopeScaledDepthBias = slopeScaledDepthBias;
        depthBiasDirty = true;
    }

    void D3D11CommandList::clearColor(uint32_t attachmentIndex, RenderColor colorValue, const RenderRect *clearRects, uint32_t clearRectsCount)
    {
        std::lock_guard lock(device->contextMutex);

        if (boundFramebuffer == nullptr || attachmentIndex >= boundFramebuffer->colorAttachmentViews.size())
            return;

        const D3D11TextureView *view = boundFramebuffer->colorAttachmentViews[attachmentIndex];
        if (view == nullptr || view->rtv == nullptr)
            return;

        device->immediateContext->ClearRenderTargetView(view->rtv.Get(), colorValue.rgba);
    }

    void D3D11CommandList::clearDepthStencil(bool clearDepth, bool clearStencil, float depthValue, uint32_t stencilValue, const RenderRect *clearRects, uint32_t clearRectsCount)
    {
        std::lock_guard lock(device->contextMutex);

        if (boundFramebuffer == nullptr || boundFramebuffer->depthAttachmentView == nullptr)
            return;

        ID3D11DepthStencilView *dsv = boundFramebuffer->depthAttachmentView->dsv.Get();
        if (dsv == nullptr)
            return;

        UINT flags = 0;
        if (clearDepth)
            flags |= D3D11_CLEAR_DEPTH;
        if (clearStencil)
            flags |= D3D11_CLEAR_STENCIL;

        device->immediateContext->ClearDepthStencilView(dsv, flags, depthValue, UINT8(stencilValue));
    }

    void D3D11CommandList::copyBufferRegion(RenderBufferReference dstBuffer, RenderBufferReference srcBuffer, uint64_t size)
    {
        std::lock_guard lock(device->contextMutex);

        if (dstBuffer.ref == nullptr || srcBuffer.ref == nullptr || size == 0)
            return;

        const auto *dst = static_cast<const D3D11Buffer *>(dstBuffer.ref);
        const auto *src = static_cast<const D3D11Buffer *>(srcBuffer.ref);

        if (!src->cpuData.empty() && dst->d3d != nullptr)
        {
            if (srcBuffer.offset + size > src->cpuData.size())
                return;

            D3D11_BOX dstBox = {};
            dstBox.left = UINT(dstBuffer.offset);
            dstBox.right = UINT(dstBuffer.offset + size);
            dstBox.top = 0;
            dstBox.bottom = 1;
            dstBox.front = 0;
            dstBox.back = 1;

            device->immediateContext->UpdateSubresource(dst->d3d.Get(), 0, &dstBox, src->cpuData.data() + srcBuffer.offset, 0, 0);
            return;
        }

        if (!src->cpuData.empty() && !dst->cpuData.empty())
        {
            if (srcBuffer.offset + size <= src->cpuData.size() && dstBuffer.offset + size <= dst->cpuData.size())
                memcpy(const_cast<uint8_t *>(dst->cpuData.data()) + dstBuffer.offset, src->cpuData.data() + srcBuffer.offset, size_t(size));
            return;
        }

        if (dst->d3d == nullptr || src->d3d == nullptr)
            return;

        D3D11_BOX srcBox = {};
        srcBox.left = UINT(srcBuffer.offset);
        srcBox.right = UINT(srcBuffer.offset + size);
        srcBox.top = 0;
        srcBox.bottom = 1;
        srcBox.front = 0;
        srcBox.back = 1;

        device->immediateContext->CopySubresourceRegion(dst->d3d.Get(), 0, UINT(dstBuffer.offset), 0, 0, src->d3d.Get(), 0, &srcBox);
    }

    static bool IsBlockCompressedFormat(RenderFormat format, UINT &outBlockBytes)
    {
        switch (format)
        {
        case RenderFormat::BC1_TYPELESS:
        case RenderFormat::BC1_UNORM:
        case RenderFormat::BC1_UNORM_SRGB:
        case RenderFormat::BC4_TYPELESS:
        case RenderFormat::BC4_UNORM:
        case RenderFormat::BC4_SNORM:
            outBlockBytes = 8;
            return true;

        case RenderFormat::BC2_TYPELESS:
        case RenderFormat::BC2_UNORM:
        case RenderFormat::BC2_UNORM_SRGB:
        case RenderFormat::BC3_TYPELESS:
        case RenderFormat::BC3_UNORM:
        case RenderFormat::BC3_UNORM_SRGB:
        case RenderFormat::BC5_TYPELESS:
        case RenderFormat::BC5_UNORM:
        case RenderFormat::BC5_SNORM:
        case RenderFormat::BC6H_TYPELESS:
        case RenderFormat::BC6H_UF16:
        case RenderFormat::BC6H_SF16:
        case RenderFormat::BC7_TYPELESS:
        case RenderFormat::BC7_UNORM:
        case RenderFormat::BC7_UNORM_SRGB:
            outBlockBytes = 16;
            return true;

        default:
            outBlockBytes = 0;
            return false;
        }
    }

    static void ComputePlacedFootprintPitches(const RenderTextureCopyLocation &location, RenderFormat fallbackFormat,
        UINT &outRowPitch, UINT &outDepthPitch, UINT &outBoxWidth, UINT &outBoxHeight)
    {
        const auto &footprint = location.placedFootprint;
        RenderFormat fmt = footprint.format != RenderFormat::UNKNOWN ? footprint.format : fallbackFormat;
        UINT width = std::max<UINT>(1u, footprint.width);
        UINT height = std::max<UINT>(1u, footprint.height);
        UINT rowTexels = footprint.rowWidth != 0 ? footprint.rowWidth : width;

        UINT blockBytes = 0;
        if (IsBlockCompressedFormat(fmt, blockBytes))
        {
            UINT blocksWide = std::max<UINT>(1u, (rowTexels + 3u) / 4u);
            UINT blocksHigh = std::max<UINT>(1u, (height + 3u) / 4u);
            outRowPitch = blocksWide * blockBytes;
            outDepthPitch = outRowPitch * blocksHigh;
            outBoxWidth = std::max<UINT>(4u, (width + 3u) & ~3u);
            outBoxHeight = std::max<UINT>(4u, (height + 3u) & ~3u);
        }
        else
        {
            UINT bpp = std::max<UINT>(1u, RenderFormatSize(fmt));
            outRowPitch = rowTexels * bpp;
            outDepthPitch = outRowPitch * height;
            outBoxWidth = width;
            outBoxHeight = height;
        }
    }

    void D3D11CommandList::copyTextureRegion(const RenderTextureCopyLocation &dstLocation, const RenderTextureCopyLocation &srcLocation, uint32_t dstX, uint32_t dstY, uint32_t dstZ, const RenderBox *srcBox)
    {
        std::lock_guard lock(device->contextMutex);

        auto context = device->immediateContext.Get();

        // Texture <-> buffer copies with placed footprints are emulated through
        // UpdateSubresource (upload) or a blocking staging copy (readback).
        if (srcLocation.type == RenderTextureCopyType::PLACED_FOOTPRINT && dstLocation.texture != nullptr)
        {
            const auto *srcBuffer = static_cast<const D3D11Buffer *>(srcLocation.buffer);
            const auto *dstTexture = static_cast<const D3D11Texture *>(dstLocation.texture);

            if (srcBuffer == nullptr || dstTexture == nullptr || dstTexture->d3d == nullptr)
                return;

            const uint8_t *basePtr = !srcBuffer->cpuData.empty()
                ? srcBuffer->cpuData.data()
                : reinterpret_cast<const uint8_t *>(srcBuffer->mappedMemory);
            if (basePtr == nullptr)
                return;

            const auto &footprint = srcLocation.placedFootprint;
            UINT sourceRowPitch = 0;
            UINT sourceDepthPitch = 0;
            UINT boxWidth = 0;
            UINT boxHeight = 0;
            ComputePlacedFootprintPitches(srcLocation, dstTexture->desc.format, sourceRowPitch, sourceDepthPitch, boxWidth, boxHeight);

            UINT mipLevels = std::max<UINT>(1u, dstTexture->desc.mipLevels);
            UINT subresource = D3D11CalcSubresource(dstLocation.subresource.mipLevel, dstLocation.subresource.arrayIndex, mipLevels);

            UINT mipWidth = std::max<UINT>(1u, dstTexture->desc.width >> dstLocation.subresource.mipLevel);
            UINT mipHeight = std::max<UINT>(1u, dstTexture->desc.height >> dstLocation.subresource.mipLevel);
            UINT mipDepth = dstTexture->desc.dimension == RenderTextureDimension::TEXTURE_3D
                ? std::max<UINT>(1u, dstTexture->desc.depth >> dstLocation.subresource.mipLevel)
                : 1u;
            UINT copyDepth = footprint.depth != 0 ? footprint.depth : 1u;

            bool isFullSubresource = (dstX == 0 && dstY == 0 && dstZ == 0 &&
                footprint.width >= mipWidth && footprint.height >= mipHeight && copyDepth >= mipDepth);

            D3D11_BOX box = {};
            box.left = dstX;
            box.top = dstY;
            box.front = dstZ;
            box.right = dstX + boxWidth;
            box.bottom = dstY + boxHeight;
            box.back = dstZ + copyDepth;

            const uint8_t *sourceData = basePtr + footprint.offset;
            context->UpdateSubresource(dstTexture->d3d.Get(), subresource,
                isFullSubresource ? nullptr : &box,
                sourceData, sourceRowPitch, sourceDepthPitch);
            return;
        }

        if (dstLocation.type == RenderTextureCopyType::PLACED_FOOTPRINT && srcLocation.texture != nullptr)
        {
            const auto *srcTexture = static_cast<const D3D11Texture *>(srcLocation.texture);
            auto *dstBuffer = const_cast<D3D11Buffer *>(static_cast<const D3D11Buffer *>(dstLocation.buffer));

            if (dstBuffer == nullptr || srcTexture == nullptr || srcTexture->d3d == nullptr)
                return;

            uint8_t *dstBasePtr = !dstBuffer->cpuData.empty()
                ? dstBuffer->cpuData.data()
                : reinterpret_cast<uint8_t *>(dstBuffer->mappedMemory);
            if (dstBasePtr == nullptr)
                return;

            Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
            D3D11_TEXTURE2D_DESC stagingDesc = {};
            stagingDesc.Width = srcTexture->desc.width;
            stagingDesc.Height = srcTexture->desc.height;
            stagingDesc.MipLevels = 1;
            stagingDesc.ArraySize = 1;
            stagingDesc.Format = ConvertTextureResourceFormat(srcTexture->desc.format);
            stagingDesc.SampleDesc.Count = 1;
            stagingDesc.Usage = D3D11_USAGE_STAGING;
            stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

            if (FAILED(device->d3d->CreateTexture2D(&stagingDesc, nullptr, staging.GetAddressOf())))
                return;

            UINT srcMipLevels = std::max<UINT>(1u, srcTexture->desc.mipLevels);
            UINT srcSubresource = D3D11CalcSubresource(srcLocation.subresource.mipLevel, srcLocation.subresource.arrayIndex, srcMipLevels);
            context->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, srcTexture->d3d.Get(), srcSubresource, nullptr);

            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
            {
                UINT dstRowPitch = 0, dstDepthPitch = 0, bw = 0, bh = 0;
                ComputePlacedFootprintPitches(dstLocation, srcTexture->desc.format, dstRowPitch, dstDepthPitch, bw, bh);

                uint8_t *destination = dstBasePtr + dstLocation.placedFootprint.offset;
                const uint8_t *source = reinterpret_cast<const uint8_t *>(mapped.pData);

                UINT rowSize = std::min<UINT>(dstRowPitch, UINT(mapped.RowPitch));
                for (uint32_t row = 0; row < srcTexture->desc.height; row++)
                    memcpy(destination + row * dstRowPitch, source + row * mapped.RowPitch, rowSize);

                context->Unmap(staging.Get(), 0);
            }
            return;
        }

        if (dstLocation.texture != nullptr && srcLocation.texture != nullptr)
        {
            const auto *dstTexture = static_cast<const D3D11Texture *>(dstLocation.texture);
            const auto *srcTexture = static_cast<const D3D11Texture *>(srcLocation.texture);
            if (dstTexture->d3d == nullptr || srcTexture->d3d == nullptr)
                return;

            UINT dstMipLevels = std::max<UINT>(1u, dstTexture->desc.mipLevels);
            UINT srcMipLevels = std::max<UINT>(1u, srcTexture->desc.mipLevels);
            UINT dstSubresource = D3D11CalcSubresource(dstLocation.subresource.mipLevel, dstLocation.subresource.arrayIndex, dstMipLevels);
            UINT srcSubresource = D3D11CalcSubresource(srcLocation.subresource.mipLevel, srcLocation.subresource.arrayIndex, srcMipLevels);

            D3D11_BOX box = {};
            const D3D11_BOX *boxPtr = nullptr;
            if (srcBox != nullptr)
            {
                box.left = srcBox->left;
                box.top = srcBox->top;
                box.front = srcBox->front;
                box.right = srcBox->right;
                box.bottom = srcBox->bottom;
                box.back = srcBox->back;
                boxPtr = &box;
            }

            context->CopySubresourceRegion(dstTexture->d3d.Get(), dstSubresource, dstX, dstY, dstZ, srcTexture->d3d.Get(), srcSubresource, boxPtr);
        }
    }

    void D3D11CommandList::copyBuffer(const RenderBuffer *dstBuffer, const RenderBuffer *srcBuffer)
    {
        if (dstBuffer == nullptr || srcBuffer == nullptr)
            return;

        const auto *dst = static_cast<const D3D11Buffer *>(dstBuffer);
        const auto *src = static_cast<const D3D11Buffer *>(srcBuffer);
        uint64_t copySize = std::min(dst->size, src->size);
        copyBufferRegion(RenderBufferReference(dstBuffer, 0), RenderBufferReference(srcBuffer, 0), copySize);
    }

    void D3D11CommandList::copyTexture(const RenderTexture *dstTexture, const RenderTexture *srcTexture)
    {
        std::lock_guard lock(device->contextMutex);

        if (dstTexture == nullptr || srcTexture == nullptr)
            return;

        const auto *dst = static_cast<const D3D11Texture *>(dstTexture);
        const auto *src = static_cast<const D3D11Texture *>(srcTexture);
        if (dst->d3d == nullptr || src->d3d == nullptr)
            return;

        device->immediateContext->CopyResource(dst->d3d.Get(), src->d3d.Get());
    }

    void D3D11CommandList::resolveTexture(const RenderTexture *dstTexture, const RenderTexture *srcTexture)
    {
        std::lock_guard lock(device->contextMutex);

        if (dstTexture == nullptr || srcTexture == nullptr)
            return;

        const auto *dst = static_cast<const D3D11Texture *>(dstTexture);
        const auto *src = static_cast<const D3D11Texture *>(srcTexture);
        if (dst->d3d == nullptr || src->d3d == nullptr)
            return;

        if (dst->desc.flags & RenderTextureFlag::DEPTH_TARGET)
            return;

        DXGI_FORMAT format = ConvertRenderTargetViewFormat(dst->desc.format);
        device->immediateContext->ResolveSubresource(dst->d3d.Get(), 0, src->d3d.Get(), 0, format);
    }

    void D3D11CommandList::resolveTextureRegion(const RenderTexture *dstTexture, uint32_t dstX, uint32_t dstY, const RenderTexture *srcTexture, const RenderRect *srcRect, RenderResolveMode resolveMode)
    {
        resolveTexture(dstTexture, srcTexture);
    }

    void D3D11CommandList::buildBottomLevelAS(const RenderAccelerationStructure *dstAccelerationStructure, RenderBufferReference scratchBuffer, const RenderBottomLevelASBuildInfo &buildInfo)
    {
        // Ray tracing is not supported on the D3D11 backend.
    }

    void D3D11CommandList::buildTopLevelAS(const RenderAccelerationStructure *dstAccelerationStructure, RenderBufferReference scratchBuffer, RenderBufferReference instancesBuffer, const RenderTopLevelASBuildInfo &buildInfo)
    {
        // Ray tracing is not supported on the D3D11 backend.
    }

    void D3D11CommandList::discardTexture(const RenderTexture *texture)
    {
        // D3D12-only fast discard hint; becomes a no-op on D3D11.
    }

    void D3D11CommandList::resetQueryPool(const RenderQueryPool *queryPool, uint32_t queryFirstIndex, uint32_t queryCount)
    {
        // D3D11 queries are consumed on read; nothing to reset.
    }

    void D3D11CommandList::writeTimestamp(const RenderQueryPool *queryPool, uint32_t queryIndex)
    {
        std::lock_guard lock(device->contextMutex);

        auto pool = const_cast<D3D11QueryPool *>(static_cast<const D3D11QueryPool *>(queryPool));
        if (pool == nullptr || queryIndex >= pool->count)
            return;

        if (queryIndex == 0 && !pool->disjointActive && pool->disjointQuery != nullptr)
        {
            device->immediateContext->Begin(pool->disjointQuery.Get());
            pool->disjointActive = true;
        }

        device->immediateContext->End(pool->timestampQueries[queryIndex].Get());

        if (queryIndex + 1 == pool->count && pool->disjointActive && pool->disjointQuery != nullptr)
        {
            device->immediateContext->End(pool->disjointQuery.Get());
            pool->disjointActive = false;
        }
    }

    // ---------------------------------------------------------------------
    // Command queue
    // ---------------------------------------------------------------------

    D3D11CommandQueue::D3D11CommandQueue(D3D11Device *device, RenderCommandListType type)
        : device(device)
        , type(type)
    {
    }

    std::unique_ptr<RenderCommandList> D3D11CommandQueue::createCommandList()
    {
        return std::make_unique<D3D11CommandList>(device, this);
    }

    std::unique_ptr<RenderSwapChain> D3D11CommandQueue::createSwapChain(RenderWindow renderWindow, uint32_t textureCount, RenderFormat format, uint32_t maxFrameLatency)
    {
        return std::make_unique<D3D11SwapChain>(device, this, renderWindow, textureCount, format, maxFrameLatency);
    }

    void D3D11CommandQueue::executeCommandLists(const RenderCommandList **commandLists, uint32_t commandListCount, RenderCommandSemaphore **waitSemaphores, uint32_t waitSemaphoreCount, RenderCommandSemaphore **signalSemaphores, uint32_t signalSemaphoreCount, RenderCommandFence *signalFence)
    {
        std::lock_guard lock(executionMutex);
        std::lock_guard contextLock(device->contextMutex);

        if (signalFence != nullptr)
        {
            auto fence = static_cast<D3D11CommandFence *>(signalFence);
            fence->signalled.store(false, std::memory_order_release);
            device->immediateContext->End(fence->eventQuery.Get());
        }

        device->immediateContext->Flush();
    }

    void D3D11CommandQueue::waitForCommandFence(RenderCommandFence *fence)
    {
        auto d3dFence = static_cast<D3D11CommandFence *>(fence);
        if (d3dFence == nullptr || d3dFence->signalled.load(std::memory_order_acquire))
            return;

        while (!d3dFence->signalled.load(std::memory_order_acquire))
        {
            {
                std::lock_guard contextLock(device->contextMutex);

                BOOL data = FALSE;
                HRESULT hr = device->immediateContext->GetData(d3dFence->eventQuery.Get(), &data, sizeof(data), 0);
                if (SUCCEEDED(hr) && data)
                {
                    d3dFence->signalled.store(true, std::memory_order_release);
                    break;
                }
            }

            Sleep(1);
        }
    }

    // ---------------------------------------------------------------------
    // Swap chain
    // ---------------------------------------------------------------------

    static DXGI_FORMAT ConvertSwapChainFormat(RenderFormat format)
    {
        return ConvertFormat(format);
    }

    D3D11SwapChain::D3D11SwapChain(D3D11Device *device, D3D11CommandQueue *queue, RenderWindow renderWindow, uint32_t textureCount, RenderFormat format, uint32_t maxFrameLatency)
        : device(device)
        , queue(queue)
        , renderWindow(renderWindow)
        , textureCount(std::max<uint32_t>(textureCount, 2u))
        , format(format)
        , maxFrameLatency(maxFrameLatency)
    {
        Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
        device->dxgiAdapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
        if (factory == nullptr)
            return;

        DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
        swapChainDesc.Width = 0;
        swapChainDesc.Height = 0;
        swapChainDesc.Format = ConvertSwapChainFormat(format);
        swapChainDesc.Stereo = FALSE;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.BufferCount = this->textureCount;
        swapChainDesc.Scaling = DXGI_SCALING_STRETCH;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapChainDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        HRESULT hr = factory->CreateSwapChainForHwnd(device->d3d.Get(), renderWindow, &swapChainDesc, nullptr, nullptr, d3d.GetAddressOf());

        if (FAILED(hr))
        {
            swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            hr = factory->CreateSwapChainForHwnd(device->d3d.Get(), renderWindow, &swapChainDesc, nullptr, nullptr, d3d.GetAddressOf());
        }

        if (FAILED(hr))
        {
            swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
            swapChainDesc.BufferCount = 1;
            swapChainDesc.Scaling = DXGI_SCALING_STRETCH;
            hr = factory->CreateSwapChainForHwnd(device->d3d.Get(), renderWindow, &swapChainDesc, nullptr, nullptr, d3d.GetAddressOf());
        }

        if (FAILED(hr))
            return;

        factory->MakeWindowAssociation(renderWindow, DXGI_MWA_NO_ALT_ENTER);

        if (maxFrameLatency != 0)
        {
            Microsoft::WRL::ComPtr<IDXGISwapChain2> swapChain2;
            if (SUCCEEDED(d3d.As(&swapChain2)))
                swapChain2->SetMaximumFrameLatency(maxFrameLatency);
        }

        Microsoft::WRL::ComPtr<IDXGIOutput> output;
        if (SUCCEEDED(d3d->GetContainingOutput(output.GetAddressOf())) && output != nullptr)
        {
            DXGI_OUTPUT_DESC outputDesc = {};
            if (SUCCEEDED(output->GetDesc(&outputDesc)))
            {
                DEVMODEW devMode = {};
                devMode.dmSize = sizeof(devMode);
                if (EnumDisplaySettingsW(outputDesc.DeviceName, ENUM_CURRENT_SETTINGS, &devMode) && devMode.dmDisplayFrequency > 1)
                    refreshRate = devMode.dmDisplayFrequency;
            }
        }

        createBuffers();
    }

    D3D11SwapChain::~D3D11SwapChain()
    {
        releaseBuffers();
    }

    void D3D11SwapChain::createBuffers()
    {
        Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain = d3d;
        if (swapChain == nullptr)
            return;

        DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
        swapChain->GetDesc1(&swapChainDesc);

        width = swapChainDesc.Width;
        height = swapChainDesc.Height;

        if (width == 0 || height == 0)
        {
            empty = true;
            return;
        }

        textures.clear();
        textureDescs.clear();

        // On D3D11 flip-model and discard swap chains, DXGI only exposes
        // buffer index 0 (GetBuffer(i > 0) returns DXGI_ERROR_INVALID_CALL)
        // and rotates the underlying flip buffers automatically on Present().
        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
        if (FAILED(hr) || backBuffer == nullptr)
        {
            empty = true;
            return;
        }

        RenderTextureDesc desc = RenderTextureDesc::Texture2D(width, height, 1, format, RenderTextureFlag::RENDER_TARGET);
        textureDescs.push_back(desc);

        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        backBuffer.As(&resource);
        textures.push_back(std::make_unique<D3D11Texture>(device, resource, desc));

        currentTextureIndex = 0;
        empty = false;
    }

    void D3D11SwapChain::releaseBuffers()
    {
        if (device != nullptr && device->immediateContext != nullptr)
        {
            std::lock_guard lock(device->contextMutex);
            device->immediateContext->OMSetRenderTargets(0, nullptr, nullptr);
            device->immediateContext->Flush();
        }

        textures.clear();
        textureDescs.clear();
    }

    bool D3D11SwapChain::present(uint32_t textureIndex, RenderCommandSemaphore **waitSemaphores, uint32_t waitSemaphoreCount)
    {
        if (d3d == nullptr || empty)
            return false;

        HRESULT hr = d3d->Present(vsyncEnabled ? 1 : 0, 0);
        currentTextureIndex = 0;
        return SUCCEEDED(hr);
    }

    void D3D11SwapChain::wait()
    {
        // Frame latency is handled by SetMaximumFrameLatency when available.
    }

    bool D3D11SwapChain::resize()
    {
        if (d3d == nullptr)
            return false;

        releaseBuffers();

        RECT clientRect = {};
        uint32_t clientWidth = 0;
        uint32_t clientHeight = 0;
        if (renderWindow != nullptr && GetClientRect(renderWindow, &clientRect))
        {
            clientWidth = uint32_t(std::max<LONG>(0, clientRect.right - clientRect.left));
            clientHeight = uint32_t(std::max<LONG>(0, clientRect.bottom - clientRect.top));
        }

        if (clientWidth == 0 || clientHeight == 0)
        {
            width = 0;
            height = 0;
            empty = true;
            return true;
        }

        HRESULT hr = d3d->ResizeBuffers(0, clientWidth, clientHeight, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr))
            return false;

        createBuffers();
        return !empty;
    }

    bool D3D11SwapChain::needsResize() const
    {
        if (d3d == nullptr || renderWindow == nullptr)
            return false;

        RECT clientRect = {};
        if (!GetClientRect(renderWindow, &clientRect))
            return false;

        uint32_t clientWidth = uint32_t(std::max<LONG>(0, clientRect.right - clientRect.left));
        uint32_t clientHeight = uint32_t(std::max<LONG>(0, clientRect.bottom - clientRect.top));
        return clientWidth != width || clientHeight != height;
    }

    void D3D11SwapChain::setVsyncEnabled(bool vsyncEnabled)
    {
        this->vsyncEnabled = vsyncEnabled;
    }

    bool D3D11SwapChain::isVsyncEnabled() const
    {
        return vsyncEnabled;
    }

    uint32_t D3D11SwapChain::getWidth() const
    {
        return width;
    }

    uint32_t D3D11SwapChain::getHeight() const
    {
        return height;
    }

    RenderTexture *D3D11SwapChain::getTexture(uint32_t textureIndex)
    {
        if (textureIndex >= textures.size())
            return nullptr;

        return textures[textureIndex].get();
    }

    uint32_t D3D11SwapChain::getTextureCount() const
    {
        return uint32_t(textures.size());
    }

    bool D3D11SwapChain::acquireTexture(RenderCommandSemaphore *signalSemaphore, uint32_t *textureIndex)
    {
        if (d3d == nullptr || textures.empty())
            return false;

        currentTextureIndex = 0;
        *textureIndex = 0;
        return true;
    }

    RenderWindow D3D11SwapChain::getWindow() const
    {
        return renderWindow;
    }

    bool D3D11SwapChain::isEmpty() const
    {
        return empty;
    }

    uint32_t D3D11SwapChain::getRefreshRate() const
    {
        return refreshRate;
    }

    // ---------------------------------------------------------------------
    // Pools and queries
    // ---------------------------------------------------------------------

    D3D11Pool::D3D11Pool(D3D11Device *device, const RenderPoolDesc &desc)
        : device(device)
    {
    }

    std::unique_ptr<RenderBuffer> D3D11Pool::createBuffer(const RenderBufferDesc &desc)
    {
        return std::make_unique<D3D11Buffer>(device, desc);
    }

    std::unique_ptr<RenderTexture> D3D11Pool::createTexture(const RenderTextureDesc &desc)
    {
        return std::make_unique<D3D11Texture>(device, desc);
    }

    D3D11QueryPool::D3D11QueryPool(D3D11Device *device, uint32_t queryCount)
        : device(device)
        , count(queryCount)
    {
        results.resize(count, 0);
        timestampQueries.resize(count);

        D3D11_QUERY_DESC queryDesc = {};
        queryDesc.Query = D3D11_QUERY_TIMESTAMP;

        for (uint32_t i = 0; i < count; i++)
            device->d3d->CreateQuery(&queryDesc, timestampQueries[i].GetAddressOf());

        queryDesc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        device->d3d->CreateQuery(&queryDesc, disjointQuery.GetAddressOf());
    }

    void D3D11QueryPool::queryResults()
    {
        std::lock_guard lock(device->contextMutex);

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
        if (FAILED(device->immediateContext->GetData(disjointQuery.Get(), &disjoint, sizeof(disjoint), 0)) || disjoint.Frequency == 0)
            disjoint.Frequency = 1000000000ULL; // Fall back to nanoseconds.

        for (uint32_t i = 0; i < count; i++)
        {
            UINT64 ticks = 0;
            if (SUCCEEDED(device->immediateContext->GetData(timestampQueries[i].Get(), &ticks, sizeof(ticks), 0)))
                results[i] = ticks * 1000000000ULL / disjoint.Frequency;
        }
    }

    const uint64_t *D3D11QueryPool::getResults() const
    {
        return results.data();
    }

    uint32_t D3D11QueryPool::getCount() const
    {
        return count;
    }

    // ---------------------------------------------------------------------
    // Device
    // ---------------------------------------------------------------------

    D3D11Device::D3D11Device(Microsoft::WRL::ComPtr<ID3D11Device> device, Microsoft::WRL::ComPtr<IDXGIAdapter> adapter)
        : d3d(device)
        , dxgiAdapter(adapter)
    {
        d3d->GetImmediateContext(immediateContext.GetAddressOf());
        d3d.As(&d3d1);
        d3d.As(&dxgiDevice);

        if (immediateContext != nullptr)
            immediateContext.As(&immediateContext1);

        DXGI_ADAPTER_DESC adapterDesc = {};
        adapter->GetDesc(&adapterDesc);

        char deviceName[128] = {};
        wcstombs(deviceName, adapterDesc.Description, sizeof(deviceName) - 1);
        description.name = deviceName;
        description.dedicatedVideoMemory = adapterDesc.DedicatedVideoMemory;

        switch (adapterDesc.VendorId)
        {
        case 0x1002: description.vendor = RenderDeviceVendor::AMD; break;
        case 0x10DE: description.vendor = RenderDeviceVendor::NVIDIA; break;
        case 0x8086: description.vendor = RenderDeviceVendor::INTEL; break;
        case 0x106B: description.vendor = RenderDeviceVendor::APPLE; break;
        default:     description.vendor = RenderDeviceVendor::UNKNOWN; break;
        }

        description.type = adapterDesc.DedicatedVideoMemory != 0 ? RenderDeviceType::DISCRETE : RenderDeviceType::INTEGRATED;

        // The D3D11 path replaces the D3D12 exclusive capabilities with their
        // bindful/SM5.0 equivalents.
        capabilities.geometryShader = true;
        capabilities.raytracing = false;
        capabilities.sampleLocations = false;
        capabilities.resolveModes = false;
        capabilities.descriptorIndexing = false; // Bindful descriptor windows.
        capabilities.scalarBlockLayout = false;
        capabilities.bufferDeviceAddress = false;
        capabilities.presentWait = false;
        capabilities.displayTiming = false;
        capabilities.maxTextureSize = 16384;
        capabilities.preferHDR = false;
        capabilities.triangleFan = false;
        capabilities.dynamicDepthBias = false;
        capabilities.uma = description.type == RenderDeviceType::INTEGRATED;
        capabilities.gpuUploadHeap = false;
        capabilities.queryPools = true;
    }

    D3D11Device::~D3D11Device()
    {
    }

    void D3D11Device::EnsurePushConstantBuffer()
    {
        if (pushConstantBuffer != nullptr)
            return;

        D3D11_BUFFER_DESC bufferDesc = {};
        bufferDesc.ByteWidth = 256;
        bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        d3d->CreateBuffer(&bufferDesc, nullptr, pushConstantBuffer.GetAddressOf());
    }

    ID3D11Buffer *D3D11Device::EnsureRootConstantBuffer(uint32_t slot)
    {
        if (slot >= std::size(rootConstantBuffers))
            return nullptr;

        if (rootConstantBuffers[slot] == nullptr)
        {
            D3D11_BUFFER_DESC bufferDesc = {};
            bufferDesc.ByteWidth = 4096;
            bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
            bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            d3d->CreateBuffer(&bufferDesc, nullptr, rootConstantBuffers[slot].GetAddressOf());
        }

        return rootConstantBuffers[slot].Get();
    }

    ID3D11Buffer *D3D11Device::UploadDynamicVertexSlice(uint32_t slot, const void *data, uint64_t byteSize)
    {
        if (slot >= std::size(dynamicVertexBuffers) || data == nullptr || byteSize == 0)
            return nullptr;

        uint64_t requiredSize = std::max<uint64_t>((byteSize + 15ull) & ~15ull, 256ull);
        if (dynamicVertexBuffers[slot] == nullptr || dynamicVertexBufferSizes[slot] < requiredSize)
        {
            uint64_t allocSize = std::max<uint64_t>(requiredSize, dynamicVertexBufferSizes[slot] * 2);
            allocSize = std::max<uint64_t>(allocSize, 64 * 1024ull);

            D3D11_BUFFER_DESC bufferDesc = {};
            bufferDesc.ByteWidth = UINT(allocSize);
            bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
            bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

            dynamicVertexBuffers[slot].Reset();
            if (FAILED(d3d->CreateBuffer(&bufferDesc, nullptr, dynamicVertexBuffers[slot].GetAddressOf())))
            {
                dynamicVertexBufferSizes[slot] = 0;
                return nullptr;
            }
            dynamicVertexBufferSizes[slot] = allocSize;
        }

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(immediateContext->Map(dynamicVertexBuffers[slot].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            memcpy(mapped.pData, data, size_t(byteSize));
            immediateContext->Unmap(dynamicVertexBuffers[slot].Get(), 0);
        }

        return dynamicVertexBuffers[slot].Get();
    }

    ID3D11Buffer *D3D11Device::UploadDynamicIndexSlice(const void *data, uint64_t byteSize)
    {
        if (data == nullptr || byteSize == 0)
            return nullptr;

        uint64_t requiredSize = std::max<uint64_t>((byteSize + 15ull) & ~15ull, 256ull);
        if (dynamicIndexBuffer == nullptr || dynamicIndexBufferSize < requiredSize)
        {
            uint64_t allocSize = std::max<uint64_t>(requiredSize, dynamicIndexBufferSize * 2);
            allocSize = std::max<uint64_t>(allocSize, 64 * 1024ull);

            D3D11_BUFFER_DESC bufferDesc = {};
            bufferDesc.ByteWidth = UINT(allocSize);
            bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
            bufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
            bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

            dynamicIndexBuffer.Reset();
            if (FAILED(d3d->CreateBuffer(&bufferDesc, nullptr, dynamicIndexBuffer.GetAddressOf())))
            {
                dynamicIndexBufferSize = 0;
                return nullptr;
            }
            dynamicIndexBufferSize = allocSize;
        }

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(immediateContext->Map(dynamicIndexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            memcpy(mapped.pData, data, size_t(byteSize));
            immediateContext->Unmap(dynamicIndexBuffer.Get(), 0);
        }

        return dynamicIndexBuffer.Get();
    }

    void D3D11Device::EnsureDummyResources()
    {
        if (dummySampler != nullptr)
            return;

        // 1x1 black textures of each dimension stand in for unused slots of the
        // emulated descriptor heap windows (replaces the bindless null
        // descriptors the other backends allocate).
        const uint32_t black = 0;
        D3D11_SUBRESOURCE_DATA initialData = {};
        initialData.pSysMem = &black;
        initialData.SysMemPitch = 4;

        for (uint32_t window = 0; window < D3D11_TEXTURE_WINDOW_COUNT; window++)
        {
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};

            if (window == D3D11_TEXTURE_WINDOW_3D)
            {
                D3D11_TEXTURE3D_DESC textureDesc = {};
                textureDesc.Width = textureDesc.Height = textureDesc.Depth = 1;
                textureDesc.MipLevels = 1;
                textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
                textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                Microsoft::WRL::ComPtr<ID3D11Texture3D> texture;
                d3d->CreateTexture3D(&textureDesc, &initialData, texture.GetAddressOf());
                texture.As(&resource);

                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
                srvDesc.Texture3D.MipLevels = 1;
            }
            else if (window == D3D11_TEXTURE_WINDOW_CUBE)
            {
                D3D11_TEXTURE2D_DESC textureDesc = {};
                textureDesc.Width = textureDesc.Height = 1;
                textureDesc.MipLevels = 1;
                textureDesc.ArraySize = 6;
                textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
                textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                textureDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;

                const uint32_t blackCube[6] = {};
                D3D11_SUBRESOURCE_DATA cubeData[6] = {};
                for (auto &data : cubeData)
                {
                    data.pSysMem = blackCube;
                    data.SysMemPitch = 4;
                }

                Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
                d3d->CreateTexture2D(&textureDesc, cubeData, texture.GetAddressOf());
                texture.As(&resource);

                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
                srvDesc.TextureCube.MipLevels = 1;
            }
            else
            {
                D3D11_TEXTURE2D_DESC textureDesc = {};
                textureDesc.Width = textureDesc.Height = 1;
                textureDesc.MipLevels = 1;
                textureDesc.ArraySize = 1;
                textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
                textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
                d3d->CreateTexture2D(&textureDesc, &initialData, texture.GetAddressOf());
                texture.As(&resource);

                srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                srvDesc.Texture2D.MipLevels = 1;
            }

            srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            d3d->CreateShaderResourceView(resource.Get(), &srvDesc, dummySrvs[window].GetAddressOf());
        }

        D3D11_SAMPLER_DESC samplerDesc = {};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        d3d->CreateSamplerState(&samplerDesc, dummySampler.GetAddressOf());
    }

    ID3D11ShaderResourceView *D3D11Device::GetDummySrv(uint32_t windowIndex)
    {
        EnsureDummyResources();
        return windowIndex < D3D11_TEXTURE_WINDOW_COUNT ? dummySrvs[windowIndex].Get() : nullptr;
    }

    ID3D11SamplerState *D3D11Device::GetDummySampler()
    {
        EnsureDummyResources();
        return dummySampler.Get();
    }

    void D3D11Device::EnsureBufferSrv(const D3D11DescriptorSet::Slot &slot)
    {
        if (slot.buffer == nullptr)
            return;

        auto buffer = const_cast<D3D11Buffer *>(slot.buffer);
        if (buffer->defaultSrv != nullptr)
            return;

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};

        if (slot.hasStructuredView)
        {
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
            srvDesc.Buffer.NumElements = UINT((slot.bufferSize != 0 ? slot.bufferSize : buffer->size) / std::max(1u, slot.structuredView.structureByteStride));
            srvDesc.Buffer.FirstElement = slot.structuredView.firstElement;
        }
        else
        {
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            srvDesc.BufferEx.NumElements = UINT((slot.bufferSize != 0 ? slot.bufferSize : buffer->size) / 4);
        }

        if (slot.formattedViewFormat != RenderFormat::UNKNOWN)
        {
            srvDesc.Format = ConvertFormat(slot.formattedViewFormat);
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
            srvDesc.Buffer.NumElements = UINT((slot.bufferSize != 0 ? slot.bufferSize : buffer->size) / RenderFormatSize(slot.formattedViewFormat));
        }
        else
        {
            srvDesc.Format = DXGI_FORMAT_UNKNOWN;
        }

        d3d->CreateShaderResourceView(buffer->d3d.Get(), &srvDesc, buffer->defaultSrv.GetAddressOf());
    }

    std::unique_ptr<RenderDescriptorSet> D3D11Device::createDescriptorSet(const RenderDescriptorSetDesc &desc)
    {
        return std::make_unique<D3D11DescriptorSet>(this, desc);
    }

    std::unique_ptr<RenderShader> D3D11Device::createShader(const void *data, uint64_t size, const char *entryPointName, RenderShaderFormat format)
    {
        auto shader = std::make_unique<D3D11Shader>();
        shader->device = this;
        shader->entryPointName = entryPointName != nullptr ? entryPointName : "main";

        // The D3D11 backend consumes Shader Model 5.0 DXBC. When handed HLSL
        // source instead (e.g. spec constant variants compiled at runtime),
        // compile it for both graphics stages based on the requested format.
        static const uint8_t dxbcMagic[4] = { 'D', 'X', 'B', 'C' };

        if (data != nullptr && size >= 4 && memcmp(data, dxbcMagic, 4) == 0)
        {
            if (FAILED(D3DCreateBlob(size, shader->bytecode.GetAddressOf())) || shader->bytecode == nullptr)
                return shader;

            memcpy(shader->bytecode->GetBufferPointer(), data, size);
            return shader;
        }

        if (data != nullptr)
        {
            std::string source(reinterpret_cast<const char *>(data), size);
            shader->hlslSource = std::move(source);

            const char *profile = format == RenderShaderFormat::SPIRV ? "ps_5_0" : "vs_5_0";
            D3D11CompileHlsl(shader->hlslSource, shader->entryPointName.c_str(), profile, shader->bytecode);
        }

        return shader;
    }

    std::unique_ptr<RenderSampler> D3D11Device::createSampler(const RenderSamplerDesc &desc)
    {
        auto sampler = std::make_unique<D3D11Sampler>();

        D3D11_SAMPLER_DESC samplerDesc = {};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;

        if (desc.anisotropyEnabled)
        {
            samplerDesc.Filter = D3D11_FILTER_ANISOTROPIC;
            samplerDesc.MaxAnisotropy = std::max(1u, desc.maxAnisotropy);
        }
        else if (desc.minFilter == RenderFilter::NEAREST && desc.magFilter == RenderFilter::NEAREST)
        {
            samplerDesc.Filter = desc.mipmapMode == RenderMipmapMode::NEAREST ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR;
        }
        else if (desc.minFilter == RenderFilter::NEAREST)
        {
            samplerDesc.Filter = D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
        }
        else if (desc.magFilter == RenderFilter::NEAREST)
        {
            // D3D11 has no combined linear-min / point-mag / point-mip token;
            // its table only carries MIN_LINEAR_MAG_MIP_POINT and
            // MIN_LINEAR_MAG_POINT_MIP_LINEAR. Encode the requested combination
            // (standard reduction) by hand - the nearest match that keeps both
            // the min and mag filters exact.
            samplerDesc.Filter = D3D11_ENCODE_BASIC_FILTER(
                D3D11_FILTER_TYPE_LINEAR, D3D11_FILTER_TYPE_POINT,
                desc.mipmapMode == RenderMipmapMode::NEAREST ? D3D11_FILTER_TYPE_POINT : D3D11_FILTER_TYPE_LINEAR,
                D3D11_FILTER_REDUCTION_TYPE_STANDARD);
        }

        samplerDesc.AddressU = ConvertAddressMode(desc.addressU);
        samplerDesc.AddressV = ConvertAddressMode(desc.addressV);
        samplerDesc.AddressW = ConvertAddressMode(desc.addressW);
        samplerDesc.MipLODBias = desc.mipLODBias;
        samplerDesc.ComparisonFunc = ConvertComparison(desc.comparisonFunc);
        samplerDesc.MinLOD = desc.minLOD;
        samplerDesc.MaxLOD = desc.maxLOD;

        switch (desc.borderColor)
        {
        case RenderBorderColor::TRANSPARENT_BLACK:
            samplerDesc.BorderColor[0] = samplerDesc.BorderColor[1] = samplerDesc.BorderColor[2] = samplerDesc.BorderColor[3] = 0.0f;
            break;
        case RenderBorderColor::OPAQUE_WHITE:
            samplerDesc.BorderColor[0] = samplerDesc.BorderColor[1] = samplerDesc.BorderColor[2] = samplerDesc.BorderColor[3] = 1.0f;
            break;
        default:
            samplerDesc.BorderColor[0] = samplerDesc.BorderColor[1] = samplerDesc.BorderColor[2] = 0.0f;
            samplerDesc.BorderColor[3] = 1.0f;
            break;
        }

        d3d->CreateSamplerState(&samplerDesc, sampler->d3d.GetAddressOf());
        return sampler;
    }

    std::unique_ptr<RenderPipeline> D3D11Device::createComputePipeline(const RenderComputePipelineDesc &desc)
    {
        auto pipeline = std::make_unique<D3D11Pipeline>();
        pipeline->device = this;
        pipeline->pipelineLayout = static_cast<const D3D11PipelineLayout *>(desc.pipelineLayout);

        const auto *shader = static_cast<const D3D11Shader *>(desc.computeShader);
        if (shader != nullptr && shader->bytecode != nullptr)
        {
            // Spec constants are baked at shader compile time on this backend;
            // desc.specConstants is intentionally ignored.
            d3d->CreateComputeShader(shader->bytecode->GetBufferPointer(), shader->bytecode->GetBufferSize(), nullptr, pipeline->computeShader.GetAddressOf());
        }

        return pipeline;
    }

    std::unique_ptr<RenderPipeline> D3D11Device::createGraphicsPipeline(const RenderGraphicsPipelineDesc &desc)
    {
        auto pipeline = std::make_unique<D3D11Pipeline>();
        pipeline->device = this;
        pipeline->pipelineLayout = static_cast<const D3D11PipelineLayout *>(desc.pipelineLayout);
        pipeline->primitiveTopology = desc.primitiveTopology;

        const auto *vertexShader = static_cast<const D3D11Shader *>(desc.vertexShader);
        const auto *pixelShader = static_cast<const D3D11Shader *>(desc.pixelShader);
        const auto *geometryShader = static_cast<const D3D11Shader *>(desc.geometryShader);

        if (vertexShader != nullptr && vertexShader->bytecode != nullptr)
            d3d->CreateVertexShader(vertexShader->bytecode->GetBufferPointer(), vertexShader->bytecode->GetBufferSize(), nullptr, pipeline->vertexShader.GetAddressOf());

        if (pixelShader != nullptr && pixelShader->bytecode != nullptr)
            d3d->CreatePixelShader(pixelShader->bytecode->GetBufferPointer(), pixelShader->bytecode->GetBufferSize(), nullptr, pipeline->pixelShader.GetAddressOf());

        if (geometryShader != nullptr && geometryShader->bytecode != nullptr)
            d3d->CreateGeometryShader(geometryShader->bytecode->GetBufferPointer(), geometryShader->bytecode->GetBufferSize(), nullptr, pipeline->geometryShader.GetAddressOf());

        if (vertexShader != nullptr && vertexShader->bytecode != nullptr && desc.inputElementsCount != 0)
        {
            std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements(desc.inputElementsCount);
            for (uint32_t i = 0; i < desc.inputElementsCount; i++)
            {
                const auto &element = desc.inputElements[i];
                auto &inputElement = inputElements[i];

                inputElement.SemanticName = element.semanticName;
                inputElement.SemanticIndex = element.semanticIndex;
                inputElement.Format = ConvertFormat(element.format);
                inputElement.InputSlot = element.slotIndex;
                inputElement.AlignedByteOffset = element.alignedByteOffset;
                inputElement.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
                inputElement.InstanceDataStepRate = 0;

                for (uint32_t j = 0; j < desc.inputSlotsCount; j++)
                {
                    if (desc.inputSlots[j].index == element.slotIndex)
                    {
                        if (desc.inputSlots[j].classification == RenderInputSlotClassification::PER_INSTANCE_DATA)
                        {
                            inputElement.InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
                            inputElement.InstanceDataStepRate = 1;
                        }
                        break;
                    }
                }
            }

            d3d->CreateInputLayout(inputElements.data(), desc.inputElementsCount,
                vertexShader->bytecode->GetBufferPointer(), vertexShader->bytecode->GetBufferSize(),
                pipeline->inputLayout.GetAddressOf());
        }

        // Blend state.
        {
            D3D11_BLEND_DESC blendDesc = {};
            blendDesc.AlphaToCoverageEnable = desc.alphaToCoverageEnabled;
            blendDesc.IndependentBlendEnable = desc.renderTargetCount > 1 ? TRUE : FALSE;

            for (uint32_t i = 0; i < RenderGraphicsPipelineDesc::MaxRenderTargets; i++)
            {
                const auto &blend = desc.renderTargetBlend[i];
                auto &target = blendDesc.RenderTarget[i];

                target.BlendEnable = blend.blendEnabled;
                target.SrcBlend = ConvertBlend(blend.blendEnabled ? blend.srcBlend : RenderBlend::ONE);
                target.DestBlend = ConvertBlend(blend.blendEnabled ? blend.dstBlend : RenderBlend::ZERO);
                target.BlendOp = ConvertBlendOp(blend.blendEnabled ? blend.blendOp : RenderBlendOperation::ADD);
                target.SrcBlendAlpha = ConvertBlend(blend.blendEnabled ? blend.srcBlendAlpha : RenderBlend::ONE);
                target.DestBlendAlpha = ConvertBlend(blend.blendEnabled ? blend.dstBlendAlpha : RenderBlend::ZERO);
                target.BlendOpAlpha = ConvertBlendOp(blend.blendEnabled ? blend.blendOpAlpha : RenderBlendOperation::ADD);
                target.RenderTargetWriteMask = ConvertColorWriteMask(blend.renderTargetWriteMask);
            }

            d3d->CreateBlendState(&blendDesc, pipeline->blendState.GetAddressOf());
        }

        // Depth stencil state.
        {
            D3D11_DEPTH_STENCIL_DESC depthDesc = {};
            depthDesc.DepthEnable = desc.depthEnabled;
            depthDesc.DepthWriteMask = desc.depthWriteEnabled ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
            depthDesc.DepthFunc = ConvertComparison(desc.depthFunction);
            depthDesc.StencilEnable = desc.stencilEnabled;
            depthDesc.StencilReadMask = UINT8(desc.stencilReadMask);
            depthDesc.StencilWriteMask = UINT8(desc.stencilWriteMask);
            depthDesc.FrontFace.StencilFailOp = ConvertStencilOp(desc.stencilFrontFace.failOp);
            depthDesc.FrontFace.StencilDepthFailOp = ConvertStencilOp(desc.stencilFrontFace.depthFailOp);
            depthDesc.FrontFace.StencilPassOp = ConvertStencilOp(desc.stencilFrontFace.passOp);
            depthDesc.FrontFace.StencilFunc = ConvertComparison(desc.stencilFrontFace.compareFunction);
            depthDesc.BackFace.StencilFailOp = ConvertStencilOp(desc.stencilBackFace.failOp);
            depthDesc.BackFace.StencilDepthFailOp = ConvertStencilOp(desc.stencilBackFace.depthFailOp);
            depthDesc.BackFace.StencilPassOp = ConvertStencilOp(desc.stencilBackFace.passOp);
            depthDesc.BackFace.StencilFunc = ConvertComparison(desc.stencilBackFace.compareFunction);

            d3d->CreateDepthStencilState(&depthDesc, pipeline->depthStencilState.GetAddressOf());
        }

        // Rasterizer state.
        {
            D3D11_RASTERIZER_DESC rasterizerDesc = {};
            rasterizerDesc.FillMode = D3D11_FILL_SOLID;

            switch (desc.cullMode)
            {
            case RenderCullMode::FRONT: rasterizerDesc.CullMode = D3D11_CULL_FRONT; break;
            case RenderCullMode::BACK:  rasterizerDesc.CullMode = D3D11_CULL_BACK; break;
            default:                    rasterizerDesc.CullMode = D3D11_CULL_NONE; break;
            }

            // Plume defines front-facing triangles as clockwise (matching
            // plume_d3d12.cpp FrontCounterClockwise = FALSE and Vulkan CW).
            rasterizerDesc.FrontCounterClockwise = FALSE;
            rasterizerDesc.DepthBias = desc.dynamicDepthBiasEnabled ? 0 : desc.depthBias;
            rasterizerDesc.DepthBiasClamp = desc.depthBiasClamp;
            rasterizerDesc.SlopeScaledDepthBias = desc.dynamicDepthBiasEnabled ? 0.0f : desc.slopeScaledDepthBias;
            rasterizerDesc.DepthClipEnable = desc.depthClipEnabled;
            rasterizerDesc.ScissorEnable = TRUE;
            rasterizerDesc.MultisampleEnable = desc.multisampling.sampleCount > 1;
            rasterizerDesc.AntialiasedLineEnable = FALSE;

            d3d->CreateRasterizerState(&rasterizerDesc, pipeline->rasterizerState.GetAddressOf());
        }

        return pipeline;
    }

    std::unique_ptr<RenderPipeline> D3D11Device::createRaytracingPipeline(const RenderRaytracingPipelineDesc &desc, const RenderPipeline *previousPipeline)
    {
        // Ray tracing is not supported on the D3D11 backend.
        return nullptr;
    }

    std::unique_ptr<RenderCommandQueue> D3D11Device::createCommandQueue(RenderCommandListType type)
    {
        return std::make_unique<D3D11CommandQueue>(this, type);
    }

    std::unique_ptr<RenderBuffer> D3D11Device::createBuffer(const RenderBufferDesc &desc)
    {
        return std::make_unique<D3D11Buffer>(this, desc);
    }

    std::unique_ptr<RenderTexture> D3D11Device::createTexture(const RenderTextureDesc &desc)
    {
        return std::make_unique<D3D11Texture>(this, desc);
    }

    std::unique_ptr<RenderAccelerationStructure> D3D11Device::createAccelerationStructure(const RenderAccelerationStructureDesc &desc)
    {
        // Ray tracing is not supported on the D3D11 backend.
        return nullptr;
    }

    std::unique_ptr<RenderPool> D3D11Device::createPool(const RenderPoolDesc &desc)
    {
        return std::make_unique<D3D11Pool>(this, desc);
    }

    std::unique_ptr<RenderPipelineLayout> D3D11Device::createPipelineLayout(const RenderPipelineLayoutDesc &desc)
    {
        auto layout = std::make_unique<D3D11PipelineLayout>();

        for (uint32_t i = 0; i < desc.pushConstantRangesCount; i++)
            layout->pushConstantRanges.push_back(desc.pushConstantRanges[i]);

        for (uint32_t i = 0; i < desc.rootDescriptorDescsCount; i++)
            layout->rootDescriptorDescs.push_back(desc.rootDescriptorDescs[i]);

        return layout;
    }

    std::unique_ptr<RenderCommandFence> D3D11Device::createCommandFence()
    {
        auto fence = std::make_unique<D3D11CommandFence>();

        D3D11_QUERY_DESC queryDesc = {};
        queryDesc.Query = D3D11_QUERY_EVENT;
        d3d->CreateQuery(&queryDesc, fence->eventQuery.GetAddressOf());

        return fence;
    }

    std::unique_ptr<RenderCommandSemaphore> D3D11Device::createCommandSemaphore()
    {
        return std::make_unique<D3D11CommandSemaphore>();
    }

    std::unique_ptr<RenderFramebuffer> D3D11Device::createFramebuffer(const RenderFramebufferDesc &desc)
    {
        auto framebuffer = std::make_unique<D3D11Framebuffer>();

        for (uint32_t i = 0; i < desc.colorAttachmentsCount; i++)
        {
            const D3D11TextureView *view = nullptr;
            if (desc.colorAttachmentViews != nullptr)
                view = static_cast<const D3D11TextureView *>(desc.colorAttachmentViews[i]);

            if (view == nullptr && desc.colorAttachments != nullptr && desc.colorAttachments[i] != nullptr)
            {
                // Fall back to the texture's default view.
                auto texture = const_cast<D3D11Texture *>(static_cast<const D3D11Texture *>(desc.colorAttachments[i]));
                texture->EnsureDefaultView();
                view = texture->defaultView.get();
            }

            framebuffer->colorAttachmentViews.push_back(view);

            if (view != nullptr)
            {
                framebuffer->width = std::max(framebuffer->width, view->width);
                framebuffer->height = std::max(framebuffer->height, view->height);
            }
        }

        if (desc.depthAttachment != nullptr)
        {
            const D3D11TextureView *view = static_cast<const D3D11TextureView *>(desc.depthAttachmentView);

            if (view == nullptr)
            {
                auto texture = const_cast<D3D11Texture *>(static_cast<const D3D11Texture *>(desc.depthAttachment));
                texture->EnsureDefaultView();
                view = texture->defaultView.get();
            }

            framebuffer->depthAttachmentView = view;
            framebuffer->depthAttachmentReadOnly = desc.depthAttachmentReadOnly;

            if (view != nullptr)
            {
                framebuffer->width = std::max(framebuffer->width, view->width);
                framebuffer->height = std::max(framebuffer->height, view->height);
            }
        }

        return framebuffer;
    }

    std::unique_ptr<RenderQueryPool> D3D11Device::createQueryPool(uint32_t queryCount)
    {
        return std::make_unique<D3D11QueryPool>(this, queryCount);
    }

    void D3D11Device::setBottomLevelASBuildInfo(RenderBottomLevelASBuildInfo &buildInfo, const RenderBottomLevelASMesh *meshes, uint32_t meshCount, bool preferFastBuild, bool preferFastTrace)
    {
    }

    void D3D11Device::setTopLevelASBuildInfo(RenderTopLevelASBuildInfo &buildInfo, const RenderTopLevelASInstance *instances, uint32_t instanceCount, bool preferFastBuild, bool preferFastTrace)
    {
    }

    void D3D11Device::setShaderBindingTableInfo(RenderShaderBindingTableInfo &tableInfo, const RenderShaderBindingGroups &groups, const RenderPipeline *pipeline, RenderDescriptorSet **descriptorSets, uint32_t descriptorSetCount)
    {
    }

    const RenderDeviceCapabilities &D3D11Device::getCapabilities() const
    {
        return capabilities;
    }

    const RenderDeviceDescription &D3D11Device::getDescription() const
    {
        return description;
    }

    RenderSampleCounts D3D11Device::getSampleCountsSupported(RenderFormat format) const
    {
        DXGI_FORMAT dxgiFormat = ConvertFormat(format);
        DXGI_FORMAT srvFormat = ConvertShaderResourceViewFormat(format);
        RenderSampleCounts result = RenderSampleCount::COUNT_1;

        for (UINT sampleCount : { 2u, 4u, 8u, 16u })
        {
            UINT qualityLevels = 0;
            if (FAILED(d3d->CheckMultisampleQualityLevels(dxgiFormat, sampleCount, &qualityLevels)) || qualityLevels == 0)
                continue;

            if (srvFormat != dxgiFormat && srvFormat != DXGI_FORMAT_UNKNOWN)
            {
                UINT srvQualityLevels = 0;
                if (FAILED(d3d->CheckMultisampleQualityLevels(srvFormat, sampleCount, &srvQualityLevels)) || srvQualityLevels == 0)
                    continue;
            }

            result |= RenderSampleCounts(sampleCount);
        }

        return result;
    }

    bool D3D11Device::beginCapture()
    {
        return false;
    }

    bool D3D11Device::endCapture()
    {
        return false;
    }

    // ---------------------------------------------------------------------
    // Interface
    // ---------------------------------------------------------------------

    D3D11Interface::D3D11Interface()
    {
        interfaceCapabilities.shaderFormat = RenderShaderFormat::DXIL;

        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))
        {
            for (UINT i = 0;; i++)
            {
                Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
                if (factory->EnumAdapters(i, adapter.GetAddressOf()) == DXGI_ERROR_NOT_FOUND)
                    break;

                DXGI_ADAPTER_DESC adapterDesc = {};
                adapter->GetDesc(&adapterDesc);

                char deviceName[128] = {};
                wcstombs(deviceName, adapterDesc.Description, sizeof(deviceName) - 1);
                deviceNames.push_back(deviceName);
            }
        }
    }

    std::unique_ptr<RenderDevice> D3D11Interface::createDevice(const std::string &preferredDeviceName)
    {
        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))
            return nullptr;

        Microsoft::WRL::ComPtr<IDXGIAdapter> firstAdapter;
        Microsoft::WRL::ComPtr<IDXGIAdapter> selectedAdapter;

        for (UINT i = 0;; i++)
        {
            Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
            if (factory->EnumAdapters(i, adapter.GetAddressOf()) == DXGI_ERROR_NOT_FOUND)
                break;

            if (firstAdapter == nullptr)
                firstAdapter = adapter;

            DXGI_ADAPTER_DESC adapterDesc = {};
            adapter->GetDesc(&adapterDesc);

            char deviceName[128] = {};
            wcstombs(deviceName, adapterDesc.Description, sizeof(deviceName) - 1);

            if (preferredDeviceName.empty() || preferredDeviceName == deviceName)
            {
                selectedAdapter = adapter;
                break;
            }
        }

        if (selectedAdapter == nullptr)
            selectedAdapter = firstAdapter;

        if (selectedAdapter == nullptr)
            return nullptr;

        UINT flags = 0;
#ifdef _DEBUG
        flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

        const D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };

        Microsoft::WRL::ComPtr<ID3D11Device> device;
        D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;

        HRESULT hr = D3D11CreateDevice(
            selectedAdapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            flags,
            featureLevels,
            UINT(std::size(featureLevels)),
            D3D11_SDK_VERSION,
            device.GetAddressOf(),
            &featureLevel,
            nullptr);

        if (FAILED(hr) && (flags & D3D11_CREATE_DEVICE_DEBUG))
        {
            // Retry without the debug layer (Graphics Tools not installed)
            // while keeping D3D_FEATURE_LEVEL_11_1 in the feature-level list.
            flags &= ~D3D11_CREATE_DEVICE_DEBUG;
            hr = D3D11CreateDevice(
                selectedAdapter.Get(),
                D3D_DRIVER_TYPE_UNKNOWN,
                nullptr,
                flags,
                featureLevels,
                UINT(std::size(featureLevels)),
                D3D11_SDK_VERSION,
                device.GetAddressOf(),
                &featureLevel,
                nullptr);
        }

        if (FAILED(hr))
        {
            // Older systems without the Windows 7 Platform Update reject
            // D3D_FEATURE_LEVEL_11_1 with E_INVALIDARG; fall back to 11_0.
            flags &= ~D3D11_CREATE_DEVICE_DEBUG;
            hr = D3D11CreateDevice(
                selectedAdapter.Get(),
                D3D_DRIVER_TYPE_UNKNOWN,
                nullptr,
                flags,
                featureLevels + 1,
                1,
                D3D11_SDK_VERSION,
                device.GetAddressOf(),
                &featureLevel,
                nullptr);
        }

        if (FAILED(hr))
            return nullptr;

        return std::make_unique<D3D11Device>(device, selectedAdapter);
    }

    const std::vector<std::string> &D3D11Interface::getDeviceNames() const
    {
        return deviceNames;
    }

    const RenderInterfaceCapabilities &D3D11Interface::getCapabilities() const
    {
        return interfaceCapabilities;
    }

    std::unique_ptr<RenderInterface> CreateD3D11Interface()
    {
        return std::make_unique<D3D11Interface>();
    }
}

#endif // _WIN32

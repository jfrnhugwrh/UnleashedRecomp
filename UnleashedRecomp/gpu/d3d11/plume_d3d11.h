//
// plume_d3d11.h
//
// EXPERIMENTAL Direct3D 11 backend for the plume render interface.
//
// This backend rewrites the render path on top of D3D11.1 so the game can run
// on GPUs without working D3D12/Vulkan drivers. Because D3D11 predates the
// explicit binding model used by the rest of the renderer, the following
// DirectX 12 exclusive features are replaced:
//
//  1. Bindless descriptor heaps (unbounded ResourceDescriptorHeap arrays with
//     descriptor indices smuggled through SharedConstants) are emulated with
//     bindful register windows: set 0/1/2 map to texture slots t0/t16/t32
//     (2D/3D/Cube, 16 slots each) and set 3 maps to sampler slots s0..s15.
//     Guest shaders are transpiled down to bounded arrays (see
//     d3d11_shader_compiler.h) and the caller stores slot indices instead of
//     global heap indices.
//
//  2. Root descriptors (raw GPU-address constant buffers on register space 4)
//     are bound through D3D11.1 *SetConstantBuffers1, which supports
//     constant-granular offsets into a buffer, exactly matching the
//     sub-allocated upload buffers used for the vertex/pixel/shared constants.
//
//  3. DXIL (Shader Model 6) shader libraries linked with the DXC linker to
//     bake specialization constants are replaced by runtime compilation of
//     transpiled HLSL with D3DCompile (Shader Model 5.0), where the
//     specialization constants are patched into the SPIR-V before the
//     transpile step. See D3D11TranspileGuestShader().
//
//  4. discardTexture() (D3D12-only resource discard hint) becomes a no-op;
//     the driver is free to keep the contents.
//
//  5. Ray tracing, acceleration structures and shader binding tables are not
//     supported; the entry points exist but return null / do nothing. The
//     game does not use ray tracing.
//
// The backend is intentionally conservative: command recording is forwarded to
// the D3D11 immediate context in submission order (the render thread is the
// only writer), while fences use D3D11 event queries so the existing
// waitForCommandFence() model keeps working.
//
// Known experimental limitations:
//  - Texture view component swizzles are approximated by format selection.
//  - Depth resolve falls back to copying the first sample.
//  - Maximum 16 texture slots per dimension window and 16 samplers.
//

#pragma once

#if defined(_WIN32)

#include <plume_render_interface.h>

#include <d3d11_1.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace plume
{
    struct D3D11Device;
    struct D3D11CommandList;
    struct D3D11CommandQueue;
    struct D3D11Texture;
    struct D3D11Buffer;

    // Register window layout used to emulate the bindless descriptor heaps.
    enum : uint32_t
    {
        D3D11_TEXTURE_WINDOW_2D = 0,
        D3D11_TEXTURE_WINDOW_3D = 1,
        D3D11_TEXTURE_WINDOW_CUBE = 2,
        D3D11_TEXTURE_WINDOW_COUNT = 3,

        D3D11_TEXTURE_WINDOW_STRIDE = 16,
        D3D11_MAX_TEXTURE_SLOTS = D3D11_TEXTURE_WINDOW_STRIDE,
        D3D11_MAX_SAMPLER_SLOTS = 16,

        // Fixed constant buffer registers used by the guest shaders after
        // register spaces are flattened (b0..b2 were "space4" on D3D12).
        D3D11_REGISTER_VERTEX_CONSTANTS = 0,
        D3D11_REGISTER_PIXEL_CONSTANTS = 1,
        D3D11_REGISTER_SHARED_CONSTANTS = 2,
        D3D11_REGISTER_PUSH_CONSTANTS = 3
    };

    struct D3D11BufferFormattedView : RenderBufferFormattedView
    {
        // Kept as a plume format (not DXGI_FORMAT) because the descriptor set
        // re-resolves it to a DXGI format plus a texel size when the view is
        // created; DXGI_FORMAT tells us nothing about the element size.
        RenderFormat format = RenderFormat::UNKNOWN;
    };

    struct D3D11Buffer : RenderBuffer
    {
        D3D11Device *device = nullptr;
        Microsoft::WRL::ComPtr<ID3D11Buffer> d3d;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> defaultSrv;
        D3D11_BUFFER_DESC desc = {};
        RenderHeapType heapType = RenderHeapType::DEFAULT;
        std::vector<uint8_t> cpuData;
        uint64_t size = 0;
        uint64_t deviceAddress = 0; // Synthetic token, only valid inside this backend.
        void *mappedMemory = nullptr;
        bool persistentlyMapped = false;

        D3D11Buffer(D3D11Device *device, const RenderBufferDesc &desc);
        ~D3D11Buffer() override;

        void *map(uint32_t subresource, const RenderRange *readRange) override;
        void unmap(uint32_t subresource, const RenderRange *writtenRange) override;
        std::unique_ptr<RenderBufferFormattedView> createBufferFormattedView(RenderFormat format) override;
        void setName(const std::string &name) override;
        uint64_t getDeviceAddress() const override;
    };

    struct D3D11TextureView : RenderTextureView
    {
        ID3D11Resource *resource = nullptr;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> readOnlyDsv;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
        RenderTextureViewDimension dimension = RenderTextureViewDimension::UNKNOWN;
        uint32_t width = 0;
        uint32_t height = 0;
    };

    struct D3D11Texture : RenderTexture
    {
        D3D11Device *device = nullptr;
        Microsoft::WRL::ComPtr<ID3D11Resource> d3d;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> defaultSrv;
        std::unique_ptr<D3D11TextureView> defaultView;
        RenderTextureDesc desc = {};

        D3D11Texture(D3D11Device *device, const RenderTextureDesc &desc);
        D3D11Texture(D3D11Device *device, Microsoft::WRL::ComPtr<ID3D11Resource> resource, const RenderTextureDesc &desc);
        ~D3D11Texture() override;

        std::unique_ptr<RenderTextureView> createTextureView(const RenderTextureViewDesc &desc) const override;
        void setName(const std::string &name) override;

        void EnsureDefaultView();
    };

    struct D3D11Sampler : RenderSampler
    {
        Microsoft::WRL::ComPtr<ID3D11SamplerState> d3d;
    };

    struct D3D11Shader : RenderShader
    {
        D3D11Device *device = nullptr;
        Microsoft::WRL::ComPtr<ID3DBlob> bytecode;
        std::string entryPointName;
        bool compute = false;

        // Set when the blob is HLSL source that still needs compilation
        // (spec constants baked per pipeline variant).
        std::string hlslSource;
        uint32_t bakedSpecConstants = 0;

        void setName(const std::string &name) override;
    };

    struct D3D11DescriptorSet : RenderDescriptorSet
    {
        D3D11Device *device = nullptr;

        struct Slot
        {
            RenderDescriptorRangeType type = RenderDescriptorRangeType::UNKNOWN;
            const D3D11Buffer *buffer = nullptr;
            uint64_t bufferSize = 0;
            RenderBufferStructuredView structuredView = {};
            bool hasStructuredView = false;
            RenderFormat formattedViewFormat = RenderFormat::UNKNOWN;
            const D3D11Texture *texture = nullptr;
            const D3D11TextureView *textureView = nullptr;
            RenderTextureLayout textureLayout = RenderTextureLayout::UNKNOWN;
            const D3D11Sampler *sampler = nullptr;
        };

        std::vector<Slot> slots;
        std::vector<RenderDescriptorRange> ranges;
        bool isSamplerSet = false;
        std::atomic<uint64_t> version = 1;

        D3D11DescriptorSet(D3D11Device *device, const RenderDescriptorSetDesc &desc);
        ~D3D11DescriptorSet() override;

        void setBuffer(uint32_t descriptorIndex, const RenderBuffer *buffer, uint64_t bufferSize, const RenderBufferStructuredView *bufferStructuredView, const RenderBufferFormattedView *bufferFormattedView) override;
        void setTexture(uint32_t descriptorIndex, const RenderTexture *texture, RenderTextureLayout textureLayout, const RenderTextureView *textureView) override;
        void setSampler(uint32_t descriptorIndex, const RenderSampler *sampler) override;
        void setAccelerationStructure(uint32_t descriptorIndex, const RenderAccelerationStructure *accelerationStructure) override;
    };

    struct D3D11PipelineLayout : RenderPipelineLayout
    {
        std::vector<RenderPushConstantRange> pushConstantRanges;
        std::vector<RenderRootDescriptorDesc> rootDescriptorDescs;
    };

    struct D3D11Pipeline : RenderPipeline
    {
        D3D11Device *device = nullptr;

        Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> geometryShader;
        Microsoft::WRL::ComPtr<ID3D11ComputeShader> computeShader;
        Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
        Microsoft::WRL::ComPtr<ID3D11BlendState> blendState;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthStencilState;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizerState;

        RenderPrimitiveTopology primitiveTopology = RenderPrimitiveTopology::TRIANGLE_LIST;
        const D3D11PipelineLayout *pipelineLayout = nullptr;

        void setName(const std::string &name) override;
        RenderPipelineProgram getProgram(const std::string &name) const override;
    };

    struct D3D11Framebuffer : RenderFramebuffer
    {
        uint32_t width = 0;
        uint32_t height = 0;

        std::vector<const D3D11TextureView *> colorAttachmentViews;
        const D3D11TextureView *depthAttachmentView = nullptr;
        bool depthAttachmentReadOnly = false;

        uint32_t getWidth() const override;
        uint32_t getHeight() const override;
    };

    struct D3D11CommandFence : RenderCommandFence
    {
        Microsoft::WRL::ComPtr<ID3D11Query> eventQuery;
        std::atomic<bool> signalled = false;
    };

    struct D3D11CommandSemaphore : RenderCommandSemaphore
    {
    };

    struct D3D11CommandList : RenderCommandList
    {
        D3D11Device *device = nullptr;
        D3D11CommandQueue *queue = nullptr;
        bool recording = false;

        // Pending state applied lazily before draws/dispatches.
        const D3D11Pipeline *boundPipeline = nullptr;
        const D3D11PipelineLayout *boundPipelineLayout = nullptr;
        const D3D11DescriptorSet *boundDescriptorSets[8] = {};
        uint64_t appliedDescriptorSetVersions[8] = {};
        uint32_t boundDescriptorSetCount = 0;

        struct RootDescriptorBinding
        {
            RenderBufferReference reference;
            bool valid = false;
            bool dirty = false;
        };
        RootDescriptorBinding boundRootDescriptors[4] = {};

        struct PushConstantRangeState
        {
            uint8_t data[256] = {};
            bool dirty = false;
        };
        PushConstantRangeState boundPushConstants[4] = {};
        Microsoft::WRL::ComPtr<ID3D11Buffer> pushConstantBuffer;

        const D3D11Framebuffer *boundFramebuffer = nullptr;
        D3D11_VIEWPORT boundViewports[8] = {};
        uint32_t boundViewportCount = 0;
        D3D11_RECT boundScissors[8] = {};
        uint32_t boundScissorCount = 0;
        bool depthBiasDirty = false;
        float depthBias = 0.0f;
        float depthBiasClamp = 0.0f;
        float slopeScaledDepthBias = 0.0f;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> dynamicRasterizerState;

        D3D11CommandList(D3D11Device *device, D3D11CommandQueue *queue);
        ~D3D11CommandList() override;

        void begin() override;
        void end() override;
        void barriers(RenderBarrierStages stages, const RenderBufferBarrier *bufferBarriers, uint32_t bufferBarriersCount, const RenderTextureBarrier *textureBarriers, uint32_t textureBarriersCount) override;
        void dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ) override;
        void traceRays(uint32_t width, uint32_t height, uint32_t depth, RenderBufferReference shaderBindingTable, const RenderShaderBindingGroupsInfo &shaderBindingGroupsInfo) override;
        void drawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation) override;
        void drawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation) override;
        void setPipeline(const RenderPipeline *pipeline) override;
        void setComputePipelineLayout(const RenderPipelineLayout *pipelineLayout) override;
        void setComputePushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size) override;
        void setComputeDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex) override;
        void setGraphicsPipelineLayout(const RenderPipelineLayout *pipelineLayout) override;
        void setGraphicsPushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size) override;
        void setGraphicsDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex) override;
        void setGraphicsRootDescriptor(RenderBufferReference bufferReference, uint32_t rootDescriptorIndex) override;
        void setRaytracingPipelineLayout(const RenderPipelineLayout *pipelineLayout) override;
        void setRaytracingPushConstants(uint32_t rangeIndex, const void *data, uint32_t offset, uint32_t size) override;
        void setRaytracingDescriptorSet(RenderDescriptorSet *descriptorSet, uint32_t setIndex) override;
        void setIndexBuffer(const RenderIndexBufferView *view) override;
        void setVertexBuffers(uint32_t startSlot, const RenderVertexBufferView *views, uint32_t viewCount, const RenderInputSlot *inputSlots) override;
        void setViewports(const RenderViewport *viewports, uint32_t count) override;
        void setScissors(const RenderRect *scissorRects, uint32_t count) override;
        void setFramebuffer(const RenderFramebuffer *framebuffer) override;
        void setDepthBias(float depthBias, float depthBiasClamp, float slopeScaledDepthBias) override;
        void clearColor(uint32_t attachmentIndex, RenderColor colorValue, const RenderRect *clearRects, uint32_t clearRectsCount) override;
        void clearDepthStencil(bool clearDepth, bool clearStencil, float depthValue, uint32_t stencilValue, const RenderRect *clearRects, uint32_t clearRectsCount) override;
        void copyBufferRegion(RenderBufferReference dstBuffer, RenderBufferReference srcBuffer, uint64_t size) override;
        void copyTextureRegion(const RenderTextureCopyLocation &dstLocation, const RenderTextureCopyLocation &srcLocation, uint32_t dstX, uint32_t dstY, uint32_t dstZ, const RenderBox *srcBox) override;
        void copyBuffer(const RenderBuffer *dstBuffer, const RenderBuffer *srcBuffer) override;
        void copyTexture(const RenderTexture *dstTexture, const RenderTexture *srcTexture) override;
        void resolveTexture(const RenderTexture *dstTexture, const RenderTexture *srcTexture) override;
        void resolveTextureRegion(const RenderTexture *dstTexture, uint32_t dstX, uint32_t dstY, const RenderTexture *srcTexture, const RenderRect *srcRect, RenderResolveMode resolveMode) override;
        void buildBottomLevelAS(const RenderAccelerationStructure *dstAccelerationStructure, RenderBufferReference scratchBuffer, const RenderBottomLevelASBuildInfo &buildInfo) override;
        void buildTopLevelAS(const RenderAccelerationStructure *dstAccelerationStructure, RenderBufferReference scratchBuffer, RenderBufferReference instancesBuffer, const RenderTopLevelASBuildInfo &buildInfo) override;
        void discardTexture(const RenderTexture *texture) override;
        void resetQueryPool(const RenderQueryPool *queryPool, uint32_t queryFirstIndex, uint32_t queryCount) override;
        void writeTimestamp(const RenderQueryPool *queryPool, uint32_t queryIndex) override;

        void applyPipelineState();
        void applyBindings(bool compute);
    };

    struct D3D11SwapChain : RenderSwapChain
    {
        D3D11Device *device = nullptr;
        D3D11CommandQueue *queue = nullptr;
        Microsoft::WRL::ComPtr<IDXGISwapChain1> d3d;
        RenderWindow renderWindow = {};
        std::vector<std::unique_ptr<D3D11Texture>> textures;
        std::vector<RenderTextureDesc> textureDescs;
        uint32_t textureCount = 0;
        RenderFormat format = RenderFormat::UNKNOWN;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t refreshRate = 0;
        bool vsyncEnabled = true;
        uint32_t maxFrameLatency = 0;
        uint32_t currentTextureIndex = 0;
        bool empty = true;

        D3D11SwapChain(D3D11Device *device, D3D11CommandQueue *queue, RenderWindow renderWindow, uint32_t textureCount, RenderFormat format, uint32_t maxFrameLatency);
        ~D3D11SwapChain() override;

        bool present(uint32_t textureIndex, RenderCommandSemaphore **waitSemaphores, uint32_t waitSemaphoreCount) override;
        void wait() override;
        bool resize() override;
        bool needsResize() const override;
        void setVsyncEnabled(bool vsyncEnabled) override;
        bool isVsyncEnabled() const override;
        uint32_t getWidth() const override;
        uint32_t getHeight() const override;
        RenderTexture *getTexture(uint32_t textureIndex) override;
        uint32_t getTextureCount() const override;
        bool acquireTexture(RenderCommandSemaphore *signalSemaphore, uint32_t *textureIndex) override;
        RenderWindow getWindow() const override;
        bool isEmpty() const override;
        uint32_t getRefreshRate() const override;

        void createBuffers();
        void releaseBuffers();
    };

    struct D3D11CommandQueue : RenderCommandQueue
    {
        D3D11Device *device = nullptr;
        RenderCommandListType type = RenderCommandListType::DIRECT;
        std::mutex executionMutex;

        D3D11CommandQueue(D3D11Device *device, RenderCommandListType type);

        std::unique_ptr<RenderCommandList> createCommandList() override;
        std::unique_ptr<RenderSwapChain> createSwapChain(RenderWindow renderWindow, uint32_t textureCount, RenderFormat format, uint32_t maxFrameLatency) override;
        void executeCommandLists(const RenderCommandList **commandLists, uint32_t commandListCount, RenderCommandSemaphore **waitSemaphores, uint32_t waitSemaphoreCount, RenderCommandSemaphore **signalSemaphores, uint32_t signalSemaphoreCount, RenderCommandFence *signalFence) override;
        void waitForCommandFence(RenderCommandFence *fence) override;
    };

    struct D3D11Pool : RenderPool
    {
        D3D11Device *device = nullptr;

        D3D11Pool(D3D11Device *device, const RenderPoolDesc &desc);

        std::unique_ptr<RenderBuffer> createBuffer(const RenderBufferDesc &desc) override;
        std::unique_ptr<RenderTexture> createTexture(const RenderTextureDesc &desc) override;
    };

    struct D3D11QueryPool : RenderQueryPool
    {
        D3D11Device *device = nullptr;
        uint32_t count = 0;
        std::vector<Microsoft::WRL::ComPtr<ID3D11Query>> timestampQueries;
        Microsoft::WRL::ComPtr<ID3D11Query> disjointQuery;
        std::vector<uint64_t> results;
        bool disjointActive = false;

        D3D11QueryPool(D3D11Device *device, uint32_t queryCount);

        void queryResults() override;
        const uint64_t *getResults() const override;
        uint32_t getCount() const override;
    };

    struct D3D11AccelerationStructure : RenderAccelerationStructure
    {
    };

    struct D3D11Device : RenderDevice
    {
        Microsoft::WRL::ComPtr<ID3D11Device> d3d;
        Microsoft::WRL::ComPtr<ID3D11Device1> d3d1;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediateContext;
        // Same object, queried for ID3D11DeviceContext1: the *1 constant buffer
        // binding entry points used for sub-allocated constant buffers live on
        // the interface, not on ID3D11DeviceContext.
        Microsoft::WRL::ComPtr<ID3D11DeviceContext1> immediateContext1;
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
        Microsoft::WRL::ComPtr<IDXGIAdapter> dxgiAdapter;

        // All command recording forwards to the single immediate context in
        // submission order; this mutex serializes the render and copy queues.
        std::mutex contextMutex;

        // Applied binding state cache shared by every command list of the
        // device, mirroring how D3D12 state persists across command lists.
        const D3D11Pipeline *appliedPipeline = nullptr;
        ID3D11RasterizerState *appliedRasterizerState = nullptr;
        const D3D11DescriptorSet *appliedDescriptorSets[8] = {};
        uint64_t appliedDescriptorSetVersions[8] = {};
        const D3D11DescriptorSet *appliedSamplerSet = nullptr;
        uint64_t appliedSamplerSetVersion = 0;

        // Emulated push constant & root constant storage (replaces D3D12 root constants/CBVs).
        Microsoft::WRL::ComPtr<ID3D11Buffer> pushConstantBuffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> rootConstantBuffers[4];

        // Dynamic vertex/index staging buffers for CPU upload allocations.
        Microsoft::WRL::ComPtr<ID3D11Buffer> dynamicVertexBuffers[16];
        uint64_t dynamicVertexBufferSizes[16] = {};
        Microsoft::WRL::ComPtr<ID3D11Buffer> dynamicIndexBuffer;
        uint64_t dynamicIndexBufferSize = 0;

        // Dummy resources bound to unused descriptor window slots so every
        // register window stays valid (replaces the bindless null descriptors).
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> dummySrvs[D3D11_TEXTURE_WINDOW_COUNT];
        Microsoft::WRL::ComPtr<ID3D11SamplerState> dummySampler;

        RenderDeviceDescription description = {};
        RenderDeviceCapabilities capabilities = {};

        D3D11Device(Microsoft::WRL::ComPtr<ID3D11Device> device, Microsoft::WRL::ComPtr<IDXGIAdapter> adapter);
        ~D3D11Device() override;

        void EnsurePushConstantBuffer();
        ID3D11Buffer *EnsureRootConstantBuffer(uint32_t slot);
        ID3D11Buffer *UploadDynamicVertexSlice(uint32_t slot, const void *data, uint64_t byteSize);
        ID3D11Buffer *UploadDynamicIndexSlice(const void *data, uint64_t byteSize);
        void EnsureDummyResources();
        ID3D11ShaderResourceView *GetDummySrv(uint32_t windowIndex);
        ID3D11SamplerState *GetDummySampler();
        void EnsureBufferSrv(const D3D11DescriptorSet::Slot &slot);

        std::unique_ptr<RenderDescriptorSet> createDescriptorSet(const RenderDescriptorSetDesc &desc) override;
        std::unique_ptr<RenderShader> createShader(const void *data, uint64_t size, const char *entryPointName, RenderShaderFormat format) override;
        std::unique_ptr<RenderSampler> createSampler(const RenderSamplerDesc &desc) override;
        std::unique_ptr<RenderPipeline> createComputePipeline(const RenderComputePipelineDesc &desc) override;
        std::unique_ptr<RenderPipeline> createGraphicsPipeline(const RenderGraphicsPipelineDesc &desc) override;
        std::unique_ptr<RenderPipeline> createRaytracingPipeline(const RenderRaytracingPipelineDesc &desc, const RenderPipeline *previousPipeline) override;
        std::unique_ptr<RenderCommandQueue> createCommandQueue(RenderCommandListType type) override;
        std::unique_ptr<RenderBuffer> createBuffer(const RenderBufferDesc &desc) override;
        std::unique_ptr<RenderTexture> createTexture(const RenderTextureDesc &desc) override;
        std::unique_ptr<RenderAccelerationStructure> createAccelerationStructure(const RenderAccelerationStructureDesc &desc) override;
        std::unique_ptr<RenderPool> createPool(const RenderPoolDesc &desc) override;
        std::unique_ptr<RenderPipelineLayout> createPipelineLayout(const RenderPipelineLayoutDesc &desc) override;
        std::unique_ptr<RenderCommandFence> createCommandFence() override;
        std::unique_ptr<RenderCommandSemaphore> createCommandSemaphore() override;
        std::unique_ptr<RenderFramebuffer> createFramebuffer(const RenderFramebufferDesc &desc) override;
        std::unique_ptr<RenderQueryPool> createQueryPool(uint32_t queryCount) override;
        void setBottomLevelASBuildInfo(RenderBottomLevelASBuildInfo &buildInfo, const RenderBottomLevelASMesh *meshes, uint32_t meshCount, bool preferFastBuild, bool preferFastTrace) override;
        void setTopLevelASBuildInfo(RenderTopLevelASBuildInfo &buildInfo, const RenderTopLevelASInstance *instances, uint32_t instanceCount, bool preferFastBuild, bool preferFastTrace) override;
        void setShaderBindingTableInfo(RenderShaderBindingTableInfo &tableInfo, const RenderShaderBindingGroups &groups, const RenderPipeline *pipeline, RenderDescriptorSet **descriptorSets, uint32_t descriptorSetCount) override;
        const RenderDeviceCapabilities &getCapabilities() const override;
        const RenderDeviceDescription &getDescription() const override;
        RenderSampleCounts getSampleCountsSupported(RenderFormat format) const override;
        bool beginCapture() override;
        bool endCapture() override;
    };

    struct D3D11Interface : RenderInterface
    {
        std::vector<std::string> deviceNames;
        RenderInterfaceCapabilities interfaceCapabilities = {};

        D3D11Interface();

        std::unique_ptr<RenderDevice> createDevice(const std::string &preferredDeviceName) override;
        const std::vector<std::string> &getDeviceNames() const override;
        const RenderInterfaceCapabilities &getCapabilities() const override;
    };

    // Entry point used by video.cpp to create the experimental backend.
    std::unique_ptr<RenderInterface> CreateD3D11Interface();
}

#endif // _WIN32

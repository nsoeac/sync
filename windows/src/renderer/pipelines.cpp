#include "renderer.hpp"

#include "../lib/lib.hpp"

static constexpr D3D12_BLEND_DESC STANDARD_BLEND_DESC = {
    .AlphaToCoverageEnable = FALSE,
    .IndependentBlendEnable = FALSE,
    .RenderTarget = { {
        .BlendEnable = TRUE,
        .LogicOpEnable = FALSE,
        .SrcBlend = D3D12_BLEND_SRC_ALPHA,
        .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
        .BlendOp = D3D12_BLEND_OP_ADD,
        .SrcBlendAlpha = D3D12_BLEND_ONE,
        .DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA,
        .BlendOpAlpha = D3D12_BLEND_OP_ADD,
        .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL,
    } },
};

static constexpr D3D12_BLEND_DESC PREMULTIPLIED_ALPHA_BLEND_DESC = {
    .AlphaToCoverageEnable = FALSE,
    .IndependentBlendEnable = FALSE,
    .RenderTarget = { {
        .BlendEnable = TRUE,
        .LogicOpEnable = FALSE,
        .SrcBlend = D3D12_BLEND_ONE,
        .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
        .BlendOp = D3D12_BLEND_OP_ADD,
        .SrcBlendAlpha = D3D12_BLEND_ONE,
        .DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA,
        .BlendOpAlpha = D3D12_BLEND_OP_ADD,
        .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL,
    } },
};

void Renderer::init_pipelines() {
    std::println("Initialising triangle pipeline");

    {
        CD3DX12_DESCRIPTOR_RANGE1 mask_descriptor_range[1] = {};
        mask_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[2] = {};
        root_parameters[0].InitAsDescriptorTable(_countof(mask_descriptor_range), mask_descriptor_range);
        root_parameters[1].InitAsConstants(2, 0); // Window dimensions.

        D3D12_STATIC_SAMPLER_DESC static_samplers[1] = {};
        static_samplers[0] = CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_MIN_MAG_MIP_POINT); // Point sampler for mask.

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, _countof(static_samplers), static_samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&triangle_pipeline.root_signature)));

        compile_shader("triangle.hlsl", "VSMain", "vs_6_6", "triangle_vs.cso");
        compile_shader("triangle.hlsl", "PSMain", "ps_6_6", "triangle_ps.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("triangle_vs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("triangle_ps.cso");

        std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
            { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
        pso_desc.pRootSignature = triangle_pipeline.root_signature.Get();
        pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
        pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
        pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        pso_desc.BlendState = STANDARD_BLEND_DESC;
        pso_desc.SampleMask = UINT_MAX;
        pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso_desc.NumRenderTargets = 1;
        pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
        pso_desc.SampleDesc.Count = 1;
        w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&triangle_pipeline.state)));
    }

    std::println("Initialising rect pipelines");

    {
        CD3DX12_DESCRIPTOR_RANGE1 mask_descriptor_range[1] = {};
        mask_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[2] = {};
        root_parameters[0].InitAsDescriptorTable(_countof(mask_descriptor_range), mask_descriptor_range);
        root_parameters[1].InitAsConstants(2, 0); // Window dimensions.

        D3D12_STATIC_SAMPLER_DESC static_samplers[1] = {};
        static_samplers[0] = CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_MIN_MAG_MIP_POINT); // Point sampler for mask.

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, _countof(static_samplers), static_samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));

        {
            w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rect_pipeline.root_signature)));

            compile_shader("rect.hlsl", "VSMain", "vs_6_6", "rect_vs.cso");
            compile_shader("rect.hlsl", "PSMain", "ps_6_6", "rect_ps.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("rect_vs.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("rect_ps.cso");

            std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
                { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "CENTRE", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "DIMENSIONS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "THICKNESS", 0, DXGI_FORMAT_R32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "RADIUS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            };

            D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
            pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
            pso_desc.pRootSignature = rect_pipeline.root_signature.Get();
            pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
            pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
            pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
            pso_desc.BlendState = STANDARD_BLEND_DESC;
            pso_desc.SampleMask = UINT_MAX;
            pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            pso_desc.NumRenderTargets = 1;
            pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
            pso_desc.SampleDesc.Count = 1;
            w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&rect_pipeline.state)));
        }

        {
            w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&filled_rect_pipeline.root_signature)));

            compile_shader("rect_fill.hlsl", "VSMain", "vs_6_6", "rect_fill_vs.cso");
            compile_shader("rect_fill.hlsl", "PSMain", "ps_6_6", "rect_fill_ps.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("rect_fill_vs.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("rect_fill_ps.cso");

            std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
                { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "CENTRE", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "DIMENSIONS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "RADIUS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            };

            D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
            pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
            pso_desc.pRootSignature = rect_pipeline.root_signature.Get();
            pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
            pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
            pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
            pso_desc.BlendState = STANDARD_BLEND_DESC;
            pso_desc.SampleMask = UINT_MAX;
            pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            pso_desc.NumRenderTargets = 1;
            pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
            pso_desc.SampleDesc.Count = 1;
            w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&filled_rect_pipeline.state)));
        }
    }

    {
        CD3DX12_DESCRIPTOR_RANGE1 mask_descriptor_range[1] = {};
        mask_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[2] = {};
        root_parameters[0].InitAsDescriptorTable(_countof(mask_descriptor_range), mask_descriptor_range);
        root_parameters[1].InitAsConstants(2, 0); // Window dimensions.

        D3D12_STATIC_SAMPLER_DESC static_samplers[1] = {};
        static_samplers[0] = CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_MIN_MAG_MIP_POINT); // Point sampler for mask.

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, _countof(static_samplers), static_samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rect_pipeline.root_signature)));

        compile_shader("rect.hlsl", "VSMain", "vs_6_6", "rect_vs.cso");
        compile_shader("rect.hlsl", "PSMain", "ps_6_6", "rect_ps.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("rect_vs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("rect_ps.cso");

        std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
            { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "CENTRE", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "DIMENSIONS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "THICKNESS", 0, DXGI_FORMAT_R32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "RADIUS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
        pso_desc.pRootSignature = rect_pipeline.root_signature.Get();
        pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
        pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
        pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        pso_desc.BlendState = STANDARD_BLEND_DESC;
        pso_desc.SampleMask = UINT_MAX;
        pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso_desc.NumRenderTargets = 1;
        pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
        pso_desc.SampleDesc.Count = 1;
        w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&rect_pipeline.state)));
    }

    std::println("Initialising texture pipeline");

    {
        CD3DX12_DESCRIPTOR_RANGE1 mask_descriptor_range[1] = {};
        mask_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_DESCRIPTOR_RANGE1 texture_descriptor_range[1] = {};
        texture_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);

        CD3DX12_ROOT_PARAMETER1 root_parameters[3] = {};
        root_parameters[0].InitAsDescriptorTable(_countof(mask_descriptor_range), mask_descriptor_range);
        root_parameters[1].InitAsConstants(2, 0); 
        root_parameters[2].InitAsDescriptorTable(_countof(texture_descriptor_range), texture_descriptor_range);

        D3D12_STATIC_SAMPLER_DESC static_samplers[2] = {};
        static_samplers[0] = CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_MIN_MAG_MIP_POINT); // Point sampler for mask.
        static_samplers[1] = CD3DX12_STATIC_SAMPLER_DESC(1);
        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, _countof(static_samplers), static_samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
            { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&texture_pipeline.root_signature)));

        compile_shader("texture.hlsl", "VSMain", "vs_6_6", "texture_vs.cso");
        compile_shader("texture.hlsl", "PSMain", "ps_6_6", "texture_ps.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("texture_vs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("texture_ps.cso");

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
        pso_desc.pRootSignature = texture_pipeline.root_signature.Get();
        pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
        pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
        pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        pso_desc.BlendState = STANDARD_BLEND_DESC;
        pso_desc.SampleMask = UINT_MAX;
        pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso_desc.NumRenderTargets = 1;
        pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
        pso_desc.SampleDesc.Count = 1;
        w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&texture_pipeline.state)));
    }

    std::println("Initialising text pipeline");

    {
        CD3DX12_DESCRIPTOR_RANGE1 mask_descriptor_range[1] = {};
        mask_descriptor_range[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[2] = {};
        root_parameters[0].InitAsDescriptorTable(_countof(mask_descriptor_range), mask_descriptor_range);
        root_parameters[1].InitAsConstants(2, 0); // Window dimensions.

        D3D12_STATIC_SAMPLER_DESC static_samplers[1] = {};
        static_samplers[0] = CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_MIN_MAG_MIP_POINT); // Point sampler for mask.

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc{};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, _countof(static_samplers), static_samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED);

        std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
            { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "SRV_INDEX", 0, DXGI_FORMAT_R32_UINT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&text_pipeline.root_signature)));

        compile_shader("text.hlsl", "VSMain", "vs_6_6", "text_vs.cso");
        compile_shader("text.hlsl", "PSMain", "ps_6_6", "text_ps.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("text_vs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("text_ps.cso");

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
        pso_desc.pRootSignature = text_pipeline.root_signature.Get();
        pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
        pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
        pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        pso_desc.BlendState = PREMULTIPLIED_ALPHA_BLEND_DESC;
        pso_desc.SampleMask = UINT_MAX;
        pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso_desc.NumRenderTargets = 1;
        pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
        pso_desc.SampleDesc.Count = 1;
        w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&text_pipeline.state)));
    }

    std::println("Initialising NV12 pipeline");

    {
        std::vector<CD3DX12_DESCRIPTOR_RANGE1> descriptor_ranges(1);
        descriptor_ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[3] = {};
        root_parameters[0].InitAsShaderResourceView(0);
        root_parameters[1].InitAsDescriptorTable(static_cast<UINT>(descriptor_ranges.size()), descriptor_ranges.data());
        root_parameters[2].InitAsConstants(2, 0);

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters);

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&nv12_pipeline.root_signature)));

        compile_shader("nv12.hlsl", "CSMain", "cs_6_6", "nv12_cs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> cs = load_shader("nv12_cs.cso");

        D3D12_COMPUTE_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.pRootSignature = nv12_pipeline.root_signature.Get();
        pso_desc.CS = CD3DX12_SHADER_BYTECODE(cs.Get());
        w32::hresult(device->CreateComputePipelineState(&pso_desc, IID_PPV_ARGS(&nv12_pipeline.state)));
    }
}
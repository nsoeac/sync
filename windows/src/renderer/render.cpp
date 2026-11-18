#include "renderer.hpp"

#include <common/utility/utility.hpp>

namespace renderer {

D3D12_GPU_DESCRIPTOR_HANDLE Renderer::get_mask_gpu_handle() {
    uint32_t srv_index = render_state.mask_enabled ? mask_resource.srv_index : mask_placeholder_resource.srv_index;
    return CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
}

void Renderer::render_texture(uint32_t srv_index) {
    if (render_state.mask_targeted) {
        throw std::runtime_error("Shouldn't draw textures onto mask"); // TODO: Remove this later.
    }

    graphics_command_list->SetPipelineState(texture_pipeline.state.Get());
    graphics_command_list->SetGraphicsRootSignature(texture_pipeline.root_signature.Get());
    graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    auto srv_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
    auto mask_handle = get_mask_gpu_handle();
    graphics_command_list->SetGraphicsRootDescriptorTable(0, mask_handle);
    graphics_command_list->SetGraphicsRootDescriptorTable(1, srv_handle);
    graphics_command_list->SetGraphicsRoot32BitConstant(2, window_dimensions.x, 0);
    graphics_command_list->SetGraphicsRoot32BitConstant(2, window_dimensions.y, 1);
    graphics_command_list->IASetVertexBuffers(0, 1, &texture_pipeline.vertices.view);
    graphics_command_list->DrawInstanced(6, 1, render_state.texture_start_vertex, 0);
    render_state.texture_start_vertex += 6;
}

void Renderer::render_text(uint32_t vertex_count) {
    if (render_state.mask_targeted) {
        throw std::runtime_error("Shouldn't draw textures onto mask"); // TODO: Remove this later.
    }

    graphics_command_list->SetPipelineState(text_pipeline.state.Get());
    ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
    graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);
    graphics_command_list->SetGraphicsRootSignature(text_pipeline.root_signature.Get());
    graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    graphics_command_list->IASetVertexBuffers(0, 1, &text_pipeline.vertices.view);
    graphics_command_list->DrawInstanced(vertex_count, 1, render_state.text_start_vertex, 0);
    render_state.text_start_vertex += vertex_count;
}

void Renderer::render_nv12(NV12_Render_State *drawable) {
    graphics_command_list->SetPipelineState(nv12_pipeline.state.Get());
    graphics_command_list->SetComputeRootSignature(nv12_pipeline.root_signature.Get());
    graphics_command_list->SetComputeRootShaderResourceView(0, drawable->buffer->GetGPUVirtualAddress());
    // TODO: This could be removed as the dimensions can be retrieved from the target texture.
    graphics_command_list->SetComputeRoot32BitConstant(2, drawable->width, 0);
    graphics_command_list->SetComputeRoot32BitConstant(2, drawable->height, 1);
    auto uav_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), drawable->uav_index, cbv_srv_uav_descriptor_size);
    graphics_command_list->SetComputeRootDescriptorTable(1, uav_handle);
    uint32_t groups_x = (drawable->width + NUM_THREADS_X - 1) / NUM_THREADS_X;
    uint32_t groups_y = (drawable->height + NUM_THREADS_Y - 1) / NUM_THREADS_Y;
    graphics_command_list->Dispatch(groups_x, groups_y, 1);

    D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(drawable->texture.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    graphics_command_list->ResourceBarrier(1, &barrier);

    render_texture(drawable->srv_index);
}

void Renderer::render_triangle(uint32_t vertex_count) {
    graphics_command_list->SetPipelineState(triangle_pipeline.state.Get());
    graphics_command_list->SetGraphicsRootSignature(triangle_pipeline.root_signature.Get());
    graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    graphics_command_list->IASetVertexBuffers(0, 1, &triangle_pipeline.vertices.view);
    graphics_command_list->DrawInstanced(vertex_count, 1, render_state.triangle_start_vertex, 0);
    render_state.triangle_start_vertex += vertex_count;
}

template <typename T>
void Renderer::render_rounded_rect(Pipeline<T> &pipeline, Rect_Drawable &drawable, uint32_t &start_vertex) {
    graphics_command_list->SetPipelineState(pipeline.state.Get());
    graphics_command_list->SetGraphicsRootSignature(pipeline.root_signature.Get());
    graphics_command_list->SetGraphicsRoot32BitConstant(0, window_dimensions.x, 0);
    graphics_command_list->SetGraphicsRoot32BitConstant(0, window_dimensions.y, 1);
    graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    graphics_command_list->IASetVertexBuffers(0, 1, &pipeline.vertices.view);
    graphics_command_list->DrawInstanced(drawable.vertex_count, 1, start_vertex, 0);
    start_vertex += drawable.vertex_count;
}

void Renderer::render() {
    static constexpr FLOAT WHITE_CLEAR_COLOUR[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static constexpr FLOAT TRANSPARENT_CLEAR_COLOUR[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const D3D12_CPU_DESCRIPTOR_HANDLE backbuffer_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), frame_index, rtv_descriptor_size);
    const D3D12_CPU_DESCRIPTOR_HANDLE mask_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), MASK_RTV_INDEX, rtv_descriptor_size);
    const D3D12_CPU_DESCRIPTOR_HANDLE mask_placeholder_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), MASK_PLACEHOLDER_RTV_INDEX, rtv_descriptor_size);

    auto clear_rtv = [this](D3D12_CPU_DESCRIPTOR_HANDLE handle, const FLOAT(clear_colour)[4]) {
        graphics_command_list->ClearRenderTargetView(handle, clear_colour, 0, nullptr);
    };

    auto untarget_mask_unchecked = [&]() {
        graphics_command_list->OMSetRenderTargets(1, &backbuffer_handle, FALSE, nullptr);

        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(mask_resource.resource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        graphics_command_list->ResourceBarrier(1, &barrier);

        render_state.mask_targeted = false;
    };

    auto draw_overloads = Overloads{
        [&](NV12_Render_State *drawable) {
            render_nv12(drawable);
        },
        [&](Text_Drawable drawable) {
            render_text(drawable.vertex_count);
        },
        [&](Triangle_Drawable drawable) {
            render_triangle(drawable.vertex_count);

            if (render_state.mask_targeted) {
                render_state.mask_drawn = true;
            }
        },
        [&](Rect_Drawable drawable) {
            render_rounded_rect(rect_pipeline, drawable, render_state.rect_start_vertex);

            if (render_state.mask_targeted) {
                render_state.mask_drawn = true;
            }
        },
        [&](Filled_Rect_Drawable drawable) {
            render_rounded_rect(filled_rect_pipeline, drawable, render_state.filled_rect_start_vertex);

            if (render_state.mask_targeted) {
                render_state.mask_drawn = true;
            }
        },
        [&](Enable_Mask) {
            if (render_state.mask_enabled) {
                throw std::runtime_error("Mask already enabled");
            }

            if (!render_state.mask_drawn) {
                throw std::runtime_error("Mask not drawn"); // TODO: Disable this check later once the mask is verified to be working.
            }

            if (render_state.mask_targeted) {
                untarget_mask_unchecked();
            }

            render_state.mask_enabled = true;
        },
        [&](Disable_Mask) {
            if (!render_state.mask_enabled) {
                throw std::runtime_error("Mask not enabled");
            }

            render_state.mask_enabled = false;
        },
        [&](Clear_Mask) {
            if (!render_state.mask_drawn) {
                throw std::runtime_error("Mask not drawn"); // TODO: Disable this check later once the mask is verified to be working.
            }

            clear_rtv(mask_handle, TRANSPARENT_CLEAR_COLOUR);

            render_state.mask_drawn = false;
        },
        [&](Target_Mask) {
            if (render_state.mask_targeted) {
                throw std::runtime_error("Mask already targeted");
            }

            D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(mask_resource.resource.Get(), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            graphics_command_list->ResourceBarrier(1, &barrier);

            graphics_command_list->OMSetRenderTargets(1, &mask_handle, FALSE, nullptr);

            render_state.mask_targeted = true;
        },
        [&](Untarget_Mask) {
            if (!render_state.mask_targeted) {
                throw std::runtime_error("Mask not targeted");
            }

            untarget_mask_unchecked();
        },
    };

    update();

    w32::hresult(command_allocator->Reset());
    w32::hresult(graphics_command_list->Reset(command_allocator.Get(), nullptr));

    upload_pending_bitmaps();

    {
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(backbuffers[frame_index].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET));
        barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(mask_resource.resource.Get(), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET));
        barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(mask_placeholder_resource.resource.Get(), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET));

        for (auto &drawable : drawables) {
            if (std::holds_alternative<NV12_Render_State *>(drawable)) {
                NV12_Render_State *rs = std::get<NV12_Render_State *>(drawable);
                barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(rs->texture.Get(), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS));
            }
        }

        graphics_command_list->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
    }

    graphics_command_list->RSSetViewports(1, &viewport);
    graphics_command_list->RSSetScissorRects(1, &scissor);

    {

        clear_rtv(backbuffer_handle, WHITE_CLEAR_COLOUR);
        clear_rtv(mask_handle, TRANSPARENT_CLEAR_COLOUR);
        clear_rtv(mask_placeholder_handle, WHITE_CLEAR_COLOUR);

        graphics_command_list->OMSetRenderTargets(1, &backbuffer_handle, FALSE, nullptr);

        std::array<D3D12_RESOURCE_BARRIER, 2> barriers;
        barriers[0] = CD3DX12_RESOURCE_BARRIER::Transition(mask_resource.resource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        barriers[1] = CD3DX12_RESOURCE_BARRIER::Transition(mask_placeholder_resource.resource.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        graphics_command_list->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
    }

    ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
    graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);

    std::ranges::for_each(drawables, [&](auto &&drawable) { std::visit(draw_overloads, std::forward<decltype(drawable)>(drawable)); });

    if (render_state.mask_targeted) {
        throw std::runtime_error("Mask targeted at end of frame");
    }

    {
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(backbuffers[frame_index].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        graphics_command_list->ResourceBarrier(1, &barrier);
    }

    graphics_command_list->Close();
    ID3D12CommandList *command_lists[] = { graphics_command_list.Get() };
    command_queue->ExecuteCommandLists(_countof(command_lists), command_lists);

    HRESULT present_result = swap_chain->Present(0, 0);
    switch (present_result) {
    case DXGI_STATUS_OCCLUDED:
        break;
    default:
        w32::hresult(present_result);
    }

    wait_for_previous_frame();
    frame_index = swap_chain->GetCurrentBackBufferIndex();

    drawables.clear();
    // TODO: Make a tuple and clear them more cleanly.
    triangle_pipeline.vertices.buffer.clear();
    texture_pipeline.vertices.buffer.clear();
    rect_pipeline.vertices.buffer.clear();
    filled_rect_pipeline.vertices.buffer.clear();
    text_pipeline.vertices.buffer.clear();
    pending_bitmaps.clear();
    render_state = {};
}

void Renderer::wait_for_previous_frame() {
    uint64_t current_fence_value = fence_value;
    w32::hresult(command_queue->Signal(fence.Get(), current_fence_value));
    fence_value++;

    if (fence->GetCompletedValue() < current_fence_value) {
        w32::hresult(fence->SetEventOnCompletion(current_fence_value, fence_event.base()));
        WaitForSingleObject(fence_event.base(), INFINITE);
    }
}

}
// Vulkan 1.1 backend. vulkan-1.dll is loaded at runtime; shaders are the same
// GLSL as the OpenGL backend, compiled to SPIR-V at build time.
#define SWGBM_HAVE_VULKAN 1
#include "../renderer.h"
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vector>
#include <algorithm>
#include "shaders_vk.inc"
#include "surfaceformat.h"

namespace swgbm {
namespace {

#define VK_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceExtensionProperties)
#define VK_INSTANCE(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) X(vkCreateDevice) \
    X(vkGetDeviceProcAddr) X(vkCreateWin32SurfaceKHR) X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define VK_DEVICE(X) \
    X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR) X(vkQueueSubmit) \
    X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) \
    X(vkAllocateMemory) X(vkFreeMemory) X(vkBindImageMemory) X(vkCreateBuffer) X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory) X(vkUnmapMemory) \
    X(vkCreateSampler) X(vkDestroySampler) X(vkCreateRenderPass) X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCreateShaderModule) X(vkDestroyShaderModule) \
    X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdBeginRenderPass) \
    X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdSetViewport) \
    X(vkCmdSetScissor) X(vkCmdPushConstants) X(vkCmdDraw) X(vkCreateFence) X(vkDestroyFence) \
    X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore)

#define DECL(n) PFN_##n n = nullptr;
VK_GLOBAL(DECL) VK_INSTANCE(DECL) VK_DEVICE(DECL)
#undef DECL
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;

struct Img { VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };

class VulkanRenderer : public Renderer {
public:
    const char* Name() const override { return "Vulkan"; }
    ~VulkanRenderer() override {
        if (dev_ && loaded_) {
            vkDeviceWaitIdle(dev_);
            DestroySwapchain();
            DestroyTarget();
            DestroyFrame();
            DestroyImg(pal_);
            DestroyImg(ov_);
            for (auto& b : ovStaging_) DestroyUpload(b);
            if (fsOverlayModule_) vkDestroyShaderModule(dev_, fsOverlayModule_, nullptr);
            if (pipePal_) vkDestroyPipeline(dev_, pipePal_, nullptr);
            for (auto l : {layoutPal_, layoutScale_}) if (l) vkDestroyPipelineLayout(dev_, l, nullptr);
            for (auto l : {dslPal_, dslScale_}) if (l) vkDestroyDescriptorSetLayout(dev_, l, nullptr);
            if (pool_) vkDestroyDescriptorPool(dev_, pool_, nullptr);
            if (rpPal_) vkDestroyRenderPass(dev_, rpPal_, nullptr);
            for (auto s : {sampNearest_, sampLinear_}) if (s) vkDestroySampler(dev_, s, nullptr);
            for (int i = 0; i < kInFlight; i++) {
                if (fence_[i]) vkDestroyFence(dev_, fence_[i], nullptr);
                if (acquireSem_[i]) vkDestroySemaphore(dev_, acquireSem_[i], nullptr);
            }
            if (cmdPool_) vkDestroyCommandPool(dev_, cmdPool_, nullptr);
            if (vsModule_) vkDestroyShaderModule(dev_, vsModule_, nullptr);
            if (fsScaleModule_) vkDestroyShaderModule(dev_, fsScaleModule_, nullptr);
            vkDestroyDevice(dev_, nullptr);
        }
        if (surface_ && vkDestroySurfaceKHR) vkDestroySurfaceKHR(inst_, surface_, nullptr);
        if (inst_ && vkDestroyInstance) vkDestroyInstance(inst_, nullptr);
    }

    bool Init(HWND hwnd) override {
        hwnd_ = hwnd;
        HMODULE m = LoadLibraryW(L"vulkan-1.dll");
        if (!m) return false;
        vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GetProcAddress(m, "vkGetInstanceProcAddr");
        if (!vkGetInstanceProcAddr) return false;
#define LOADG(n) n = (PFN_##n)vkGetInstanceProcAddr(nullptr, #n); if (!n) return false;
        VK_GLOBAL(LOADG)
#undef LOADG
        VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "SWGB Modern";
        app.apiVersion = VK_API_VERSION_1_1;
        const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &app;
        ici.enabledExtensionCount = 2;
        ici.ppEnabledExtensionNames = exts;
        if (vkCreateInstance(&ici, nullptr, &inst_) != VK_SUCCESS) { LOG("Vulkan: vkCreateInstance failed"); return false; }
#define LOADI(n) n = (PFN_##n)vkGetInstanceProcAddr(inst_, #n); if (!n) { LOG("Vulkan: missing " #n); return false; }
        VK_INSTANCE(LOADI)
#undef LOADI
        VkWin32SurfaceCreateInfoKHR sci = {VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        sci.hinstance = GetModuleHandleW(nullptr);
        sci.hwnd = hwnd;
        if (vkCreateWin32SurfaceKHR(inst_, &sci, nullptr, &surface_) != VK_SUCCESS) return false;

        uint32_t n = 0;
        vkEnumeratePhysicalDevices(inst_, &n, nullptr);
        std::vector<VkPhysicalDevice> devs(n);
        vkEnumeratePhysicalDevices(inst_, &n, devs.data());
        int bestScore = -1;
        for (auto d : devs) {
            uint32_t qn = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qs.data());
            for (uint32_t i = 0; i < qn; i++) {
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface_, &present);
                if ((qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                    VkPhysicalDeviceProperties pr;
                    vkGetPhysicalDeviceProperties(d, &pr);
                    int score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
                    if (score > bestScore) { bestScore = score; phys_ = d; qfam_ = i; }
                    break;
                }
            }
        }
        if (!phys_) { LOG("Vulkan: no suitable device"); return false; }
        VkPhysicalDeviceProperties pr;
        vkGetPhysicalDeviceProperties(phys_, &pr);
        LOG("Vulkan: %s (api %u.%u)", pr.deviceName, VK_VERSION_MAJOR(pr.apiVersion), VK_VERSION_MINOR(pr.apiVersion));
        vkGetPhysicalDeviceMemoryProperties(phys_, &memProps_);
        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qci.queueFamilyIndex = qfam_;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;
        const char* dexts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = 1;
        dci.ppEnabledExtensionNames = dexts;
        if (vkCreateDevice(phys_, &dci, nullptr, &dev_) != VK_SUCCESS) return false;
#define LOADD(n) n = (PFN_##n)vkGetDeviceProcAddr(dev_, #n); if (!n) { LOG("Vulkan: missing " #n); return false; }
        VK_DEVICE(LOADD)
#undef LOADD
        loaded_ = true;
        CalmDriver(L"amdvlk32.dll");
        vkGetDeviceQueue(dev_, qfam_, 0, &queue_);

        VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpi.queueFamilyIndex = qfam_;
        if (vkCreateCommandPool(dev_, &cpi, nullptr, &cmdPool_) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = cmdPool_;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = kInFlight;
        if (vkAllocateCommandBuffers(dev_, &cai, cmdBufs_) != VK_SUCCESS) return false;
        VkFenceCreateInfo fci = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkSemaphoreCreateInfo smi = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (int i = 0; i < kInFlight; i++) {
            if (vkCreateFence(dev_, &fci, nullptr, &fence_[i]) != VK_SUCCESS ||
                vkCreateSemaphore(dev_, &smi, nullptr, &acquireSem_[i]) != VK_SUCCESS) return false;
        }

        if (!CreateStatic()) return false;
        return CreateSwapchain();
    }

    // The picture to draw into is taken before the presenter copies the game's
    // frame: that wait is for the screen, and the copy would be old after it.
    void WaitForNextFrame() override { Acquire(100000000); }

    bool Present(const Frame& f, const Viewport& vp, int cw, int ch, const PresentOptions& opt) override {
        if (cw <= 0 || ch <= 0) return true;
        if (opt.vsync != vsync_ || (int)extent_.width != cw || (int)extent_.height != ch) {
            vsync_ = opt.vsync; whole_ = opt.whole;
            if (!Recreate()) return false;
        }
        if (f.width != fw_ || f.height != fh_) { vkDeviceWaitIdle(dev_); if (!CreateFrame(f.width, f.height)) return false; }

        VkResult r = Acquire(1000000000);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!Recreate()) return false;
            r = Acquire(1000000000);
        }
        // the window is changing or not on the screen: again with the next frame
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_TIMEOUT || r == VK_NOT_READY) { retry_ = true; return true; }
        if (r != VK_SUCCESS) { LOG("Vulkan: acquire failed %d", r); return false; }
        cur_ = (cur_ + 1) % kInFlight;
        cmd_ = cmdBufs_[cur_];
        acquired_ = false;
        const uint32_t imageIndex = image_;
        vkResetFences(dev_, 1, &fence_[cur_]);

        // upload changed rows + palette through this frame's staging buffer
        const bool rows = allDirty_ || f.dirtyY1 > f.dirtyY0, pal = allDirty_ || f.paletteChanged;
        uint8_t* p = staging_[cur_].ptr;

        vkResetCommandBuffer(cmd_, 0);
        VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd_, &bi);
        if (rows) {
            copies_.clear();
            f.DirtyParts(allDirty_, [&](int x0, int y0, int x1, int y1) { AddRows(p, f.pixels.data(), 1, f.width, y0, y1, 0, x0, x1); });
            CopyTo(idx_, idxValid_, staging_[cur_].buf);
        }
        if (pal) {
            copies_.clear();
            AddRows(p + palOffset_, f.palette, 4, 256, 0, 1, palOffset_);
            CopyTo(pal_, palValid_, staging_[cur_].buf);
        }
        const bool resolve = allDirty_ || f.Dirty();   // otherwise the frame image is still current
        allDirty_ = false;
        bool drawOverlay = UploadOverlay();

        // pass 1: palette resolve into frame image
        VkRenderPassBeginInfo rb = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        if (resolve) {
            rb.renderPass = rpPal_;
            rb.framebuffer = frameFb_;
            rb.renderArea.extent = {(uint32_t)f.width, (uint32_t)f.height};
            vkCmdBeginRenderPass(cmd_, &rb, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipePal_);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layoutPal_, 0, 1, &setPal_, 0, nullptr);
            VkViewport v1 = {0, 0, (float)f.width, (float)f.height, 0, 1};
            VkRect2D s1 = {{0, 0}, {(uint32_t)f.width, (uint32_t)f.height}};
            vkCmdSetViewport(cmd_, 0, 1, &v1);
            vkCmdSetScissor(cmd_, 0, 1, &s1);
            vkCmdDraw(cmd_, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd_);
        }

        // pass 2: scale into swapchain image
        VkClearValue clear = {};
        clear.color.float32[3] = 1.0f;
        rb.renderPass = rpScale_;
        rb.framebuffer = fbs_[imageIndex];
        rb.renderArea.extent = extent_;
        rb.clearValueCount = 1;
        rb.pClearValues = &clear;
        vkCmdBeginRenderPass(cmd_, &rb, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeScale_);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layoutScale_, 0, 1, &setScale_, 0, nullptr);
        if (!(overlay_ && overlay_->visible && overlay_->hideFrame))
            for (const Region& rg : RegionsFor(vp, opt)) {
                VkViewport v2 = {(float)rg.x, (float)rg.y, (float)rg.w, (float)rg.h, 0, 1};
                VkRect2D s2 = {{std::max(0, rg.x), std::max(0, rg.y)}, {(uint32_t)rg.w, (uint32_t)rg.h}};
                vkCmdSetViewport(cmd_, 0, 1, &v2);
                vkCmdSetScissor(cmd_, 0, 1, &s2);
                ScaleConstants sc = {};
                sc.srcSize[0] = (float)f.width; sc.srcSize[1] = (float)f.height; sc.srcSize[2] = 1.0f / f.width; sc.srcSize[3] = 1.0f / f.height;
                sc.dstSize[0] = (float)rg.w; sc.dstSize[1] = (float)rg.h; sc.dstSize[2] = 1.0f / rg.w; sc.dstSize[3] = 1.0f / rg.h;
                sc.filter = (int)rg.filter;
                sc.uvRect[0] = rg.u0; sc.uvRect[1] = rg.v0; sc.uvRect[2] = rg.u1 - rg.u0; sc.uvRect[3] = rg.v1 - rg.v0;
                vkCmdPushConstants(cmd_, layoutScale_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(sc), &sc);
                vkCmdDraw(cmd_, 3, 1, 0, 0);
            }
        if (drawOverlay) DrawOverlay(f, vp);
        vkCmdEndRenderPass(cmd_);
        vkEndCommandBuffer(cmd_);

        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &acquireSem_[cur_];
        si.pWaitDstStageMask = &waitStage;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd_;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &renderSems_[imageIndex];
        if (vkQueueSubmit(queue_, 1, &si, fence_[cur_]) != VK_SUCCESS) { LOG("Vulkan: submit failed"); return false; }
        VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &renderSems_[imageIndex];
        pi.swapchainCount = 1;
        pi.pSwapchains = &swapchain_;
        pi.pImageIndices = &imageIndex;
        r = vkQueuePresentKHR(queue_, &pi);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { retry_ = true; return Recreate(); }
        if (r == VK_SUBOPTIMAL_KHR) {   // shown, but a new swapchain may fit better. Some drivers say so for every picture.
            if (GetTickCount64() - recreated_ < 1000) return true;
            return Recreate();
        }
        if (r != VK_SUCCESS) { LOG("Vulkan: present failed %d", r); return false; }
        return true;
    }

private:
    struct Upload { VkBuffer buf = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; uint8_t* ptr = nullptr; };   // written by us, read by the GPU
    bool CreateUpload(Upload& u, VkDeviceSize size) {
        VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = size;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (vkCreateBuffer(dev_, &bci, nullptr, &u.buf) != VK_SUCCESS) return false;
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(dev_, u.buf, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = MemType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        return ai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(dev_, &ai, nullptr, &u.mem) == VK_SUCCESS &&
               vkBindBufferMemory(dev_, u.buf, u.mem, 0) == VK_SUCCESS && vkMapMemory(dev_, u.mem, 0, VK_WHOLE_SIZE, 0, (void**)&u.ptr) == VK_SUCCESS;
    }
    void DestroyUpload(Upload& u) {
        if (u.ptr) vkUnmapMemory(dev_, u.mem);
        if (u.buf) vkDestroyBuffer(dev_, u.buf, nullptr);
        if (u.mem) vkFreeMemory(dev_, u.mem, nullptr);
        u = Upload();
    }

    // Waits until the next picture of the swapchain is free and its commands are done.
    VkResult Acquire(uint64_t timeout) {
        if (acquired_) return VK_SUCCESS;
        if (!swapchain_) return VK_ERROR_OUT_OF_DATE_KHR;
        const int next = (cur_ + 1) % kInFlight;
        VkResult r = vkWaitForFences(dev_, 1, &fence_[next], VK_TRUE, timeout);
        if (r == VK_SUCCESS) r = vkAcquireNextImageKHR(dev_, swapchain_, timeout, acquireSem_[next], VK_NULL_HANDLE, &image_);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return r;
        acquired_ = true;
        return VK_SUCCESS;
    }
    // A new swapchain for the window as it is now.
    bool Recreate() {
        vkDeviceWaitIdle(dev_);
        recreated_ = GetTickCount64();
        if (acquired_) {   // its semaphore is signalled, and no one will wait for it any more
            VkSemaphore& s = acquireSem_[(cur_ + 1) % kInFlight];
            vkDestroySemaphore(dev_, s, nullptr);
            s = VK_NULL_HANDLE;
            VkSemaphoreCreateInfo smi = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (vkCreateSemaphore(dev_, &smi, nullptr, &s) != VK_SUCCESS) return false;
            acquired_ = false;
        }
        return CreateSwapchain();
    }

    // Overlay upload (outside the render pass) - returns whether to draw it.
    bool UploadOverlay() {
        const Overlay* o = overlay_;
        if (!o || !o->visible || o->width <= 0 || o->height <= 0) return false;
        bool full = false;
        if (o->width != ovW_ || o->height != ovH_) {
            vkDeviceWaitIdle(dev_);
            DestroyImg(ov_);
            ovW_ = ovH_ = 0; ovValid_ = false;
            for (auto& b : ovStaging_) DestroyUpload(b);
            if (!CreateImg(ov_, o->width, o->height, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return false;
            for (auto& b : ovStaging_) if (!CreateUpload(b, (VkDeviceSize)o->width * o->height * 4)) return false;
            VkDescriptorImageInfo ii = {sampLinear_, ov_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            wr.dstSet = ovSet_; wr.descriptorCount = 1; wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr.pImageInfo = &ii;
            vkUpdateDescriptorSets(dev_, 1, &wr, 0, nullptr);
            ovW_ = o->width; ovH_ = o->height; ovValid_ = false; full = true;
        }
        if (full || o->dirtyY1 > o->dirtyY0) {
            copies_.clear();
            o->DirtyRows(full, o->height, [&](int y0, int y1) { AddRows(ovStaging_[cur_].ptr, o->pixels.data(), 4, o->width, y0, y1); });
            CopyTo(ov_, ovValid_, ovStaging_[cur_].buf);
        }
        return ovValid_;
    }
    void DrawOverlay(const Frame& f, const Viewport& vp) {
        float x, y, w, h;
        OverlayRect(*overlay_, f, vp, x, y, w, h);
        VkViewport v = {x, y, w, h, 0, 1};
        VkRect2D sr = {{std::max(0, (int32_t)x), std::max(0, (int32_t)y)}, {(uint32_t)(w + 0.5f), (uint32_t)(h + 0.5f)}};
        vkCmdSetViewport(cmd_, 0, 1, &v);
        vkCmdSetScissor(cmd_, 0, 1, &sr);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeOverlay_);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layoutScale_, 0, 1, &ovSet_, 0, nullptr);
        vkCmdDraw(cmd_, 3, 1, 0, 0);
    }

    // Puts rows of a picture into an upload buffer and notes them for CopyTo.
    void AddRows(uint8_t* to, const void* from, int bytes, int w, int y0, int y1, VkDeviceSize offset = 0, int x0 = 0, int x1 = -1) {
        const size_t row = (size_t)w * bytes, left = (size_t)x0 * bytes;
        if (x1 < 0) x1 = w;
        if (x1 - x0 == w) memcpy(to + y0 * row, (const uint8_t*)from + y0 * row, (size_t)(y1 - y0) * row);
        else for (int y = y0; y < y1; y++) memcpy(to + y * row + left, (const uint8_t*)from + y * row + left, (size_t)(x1 - x0) * bytes);
        VkBufferImageCopy c = {};
        c.bufferOffset = offset + (VkDeviceSize)y0 * row + left;
        c.bufferRowLength = (uint32_t)w;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageOffset = {x0, y0, 0};
        c.imageExtent = {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0), 1};
        copies_.push_back(c);
    }
    // The rest of the image keeps its contents once it has any.
    void CopyTo(Img& im, bool& valid, VkBuffer from) {
        Barrier(im.img, valid ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                valid ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                valid ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        vkCmdCopyBufferToImage(cmd_, from, im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)copies_.size(), copies_.data());
        Barrier(im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        valid = true;
    }

    uint32_t MemType(uint32_t bits, VkMemoryPropertyFlags flags) {
        for (uint32_t i = 0; i < memProps_.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (memProps_.memoryTypes[i].propertyFlags & flags) == flags) return i;
        return UINT32_MAX;
    }
    void Barrier(VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da,
                 VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from; b.newLayout = to; b.srcAccessMask = sa; b.dstAccessMask = da;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd_, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    bool CreateImg(Img& im, int w, int h, VkFormat fmt, VkImageUsageFlags usage) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {(uint32_t)w, (uint32_t)h, 1};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev_, &ii, nullptr, &im.img) != VK_SUCCESS) return false;
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(dev_, im.img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = MemType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(dev_, &ai, nullptr, &im.mem) != VK_SUCCESS ||
            vkBindImageMemory(dev_, im.img, im.mem, 0) != VK_SUCCESS) return false;
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = im.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(dev_, &vi, nullptr, &im.view) == VK_SUCCESS;
    }
    void DestroyImg(Img& im) {
        if (im.view) vkDestroyImageView(dev_, im.view, nullptr);
        if (im.img) vkDestroyImage(dev_, im.img, nullptr);
        if (im.mem) vkFreeMemory(dev_, im.mem, nullptr);
        im = Img();
    }
    VkShaderModule Module(const uint32_t* code, size_t bytes) {
        VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes;
        ci.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        vkCreateShaderModule(dev_, &ci, nullptr, &m);
        return m;
    }
    VkRenderPass RenderPass(VkFormat fmt, bool toPresent) {
        VkAttachmentDescription a = {};
        a.format = fmt; a.samples = VK_SAMPLE_COUNT_1_BIT;
        a.loadOp = toPresent ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        a.finalLayout = toPresent ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp = {};
        sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sp.colorAttachmentCount = 1;
        sp.pColorAttachments = &ref;
        VkSubpassDependency dep[2] = {};
        dep[0].srcSubpass = VK_SUBPASS_EXTERNAL; dep[0].dstSubpass = 0;
        dep[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].srcSubpass = 0; dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo ci = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ci.attachmentCount = 1; ci.pAttachments = &a;
        ci.subpassCount = 1; ci.pSubpasses = &sp;
        ci.dependencyCount = 2; ci.pDependencies = dep;
        VkRenderPass rp = VK_NULL_HANDLE;
        vkCreateRenderPass(dev_, &ci, nullptr, &rp);
        return rp;
    }
    VkPipeline Pipeline(VkRenderPass rp, VkPipelineLayout layout, VkShaderModule vs, VkShaderModule fs, bool blend = false) {
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = vs; st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = fs; st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1; vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState cba = {};
        cba.colorWriteMask = 0xF;
        if (blend) {
            cba.blendEnable = VK_TRUE;
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cba.colorBlendOp = VK_BLEND_OP_ADD;
            cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cba.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &cba;
        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo pi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 2; pi.pStages = st; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia;
        pi.pViewportState = &vps; pi.pRasterizationState = &rs; pi.pMultisampleState = &ms; pi.pColorBlendState = &cb;
        pi.pDynamicState = &ds; pi.layout = layout; pi.renderPass = rp;
        VkPipeline p = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(dev_, VK_NULL_HANDLE, 1, &pi, nullptr, &p);
        return p;
    }
    bool CreateStatic() {
        bool ok = true;
        VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ok &= vkCreateSampler(dev_, &sci, nullptr, &sampNearest_) == VK_SUCCESS;
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        ok &= vkCreateSampler(dev_, &sci, nullptr, &sampLinear_) == VK_SUCCESS;

        VkDescriptorSetLayoutBinding b[2] = {};
        b[0].binding = 0; b[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; b[0].descriptorCount = 1; b[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        b[1] = b[0]; b[1].binding = 1;
        VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 2; dl.pBindings = b;
        ok &= vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &dslPal_) == VK_SUCCESS;
        dl.bindingCount = 1;
        ok &= vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &dslScale_) == VK_SUCCESS;
        VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1; pl.pSetLayouts = &dslPal_;
        ok &= vkCreatePipelineLayout(dev_, &pl, nullptr, &layoutPal_) == VK_SUCCESS;
        VkPushConstantRange pcr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(ScaleConstants)};
        pl.pSetLayouts = &dslScale_;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pcr;
        ok &= vkCreatePipelineLayout(dev_, &pl, nullptr, &layoutScale_) == VK_SUCCESS;
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6};
        VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = 3; dp.poolSizeCount = 1; dp.pPoolSizes = &ps;
        ok &= vkCreateDescriptorPool(dev_, &dp, nullptr, &pool_) == VK_SUCCESS;
        VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool = pool_; da.descriptorSetCount = 1; da.pSetLayouts = &dslPal_;
        ok &= vkAllocateDescriptorSets(dev_, &da, &setPal_) == VK_SUCCESS;
        da.pSetLayouts = &dslScale_;
        ok &= vkAllocateDescriptorSets(dev_, &da, &setScale_) == VK_SUCCESS;

        rpPal_ = RenderPass(VK_FORMAT_R8G8B8A8_UNORM, false);
        VkShaderModule vs = Module(kVkVertex, sizeof(kVkVertex)), fp = Module(kVkPalette, sizeof(kVkPalette)), fsc = Module(kVkScale, sizeof(kVkScale));
        pipePal_ = Pipeline(rpPal_, layoutPal_, vs, fp);
        vsModule_ = vs; fsScaleModule_ = fsc;
        fsOverlayModule_ = Module(kVkOverlay, sizeof(kVkOverlay));
        {
            VkDescriptorSetAllocateInfo oa = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            oa.descriptorPool = pool_; oa.descriptorSetCount = 1; oa.pSetLayouts = &dslScale_;
            ok &= vkAllocateDescriptorSets(dev_, &oa, &ovSet_) == VK_SUCCESS;
        }
        vkDestroyShaderModule(dev_, fp, nullptr);
        if (!ok || !pipePal_ || !rpPal_ || !vsModule_ || !fsScaleModule_ || !fsOverlayModule_) { LOG("Vulkan: not all objects could be created"); return false; }
        if (!CreateImg(pal_, 256, 1, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return false;
        return true;
    }
    void DestroyFrame() {
        if (frameFb_) { vkDestroyFramebuffer(dev_, frameFb_, nullptr); frameFb_ = VK_NULL_HANDLE; }
        DestroyImg(idx_);
        DestroyImg(frame_);
        for (auto& b : staging_) DestroyUpload(b);
        idxValid_ = false;
    }
    bool CreateFrame(int w, int h) {
        DestroyFrame();
        if (!CreateImg(idx_, w, h, VK_FORMAT_R8_UINT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return false;
        if (!CreateImg(frame_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) return false;
        VkFramebufferCreateInfo fi = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = rpPal_; fi.attachmentCount = 1; fi.pAttachments = &frame_.view;
        fi.width = w; fi.height = h; fi.layers = 1;
        if (vkCreateFramebuffer(dev_, &fi, nullptr, &frameFb_) != VK_SUCCESS) return false;
        palOffset_ = ((VkDeviceSize)w * h + 255) & ~(VkDeviceSize)255;
        for (auto& b : staging_) if (!CreateUpload(b, palOffset_ + 1024)) return false;
        allDirty_ = true;
        VkDescriptorImageInfo ii[2] = {{sampNearest_, idx_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                      {sampNearest_, pal_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkDescriptorImageInfo fi2 = {sampLinear_, frame_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        wr[0].dstSet = setPal_; wr[0].descriptorCount = 2; wr[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr[0].pImageInfo = ii;
        wr[1].dstSet = setScale_; wr[1].descriptorCount = 1; wr[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr[1].pImageInfo = &fi2;
        vkUpdateDescriptorSets(dev_, 2, wr, 0, nullptr);
        fw_ = w; fh_ = h;
        return true;
    }
    void DestroyViews() {
        for (auto fb : fbs_) vkDestroyFramebuffer(dev_, fb, nullptr);
        for (auto v : views_) vkDestroyImageView(dev_, v, nullptr);
        for (auto s : renderSems_) vkDestroySemaphore(dev_, s, nullptr);
        fbs_.clear(); views_.clear(); renderSems_.clear();
    }
    void DestroySwapchain() {
        DestroyViews();
        if (swapchain_) { vkDestroySwapchainKHR(dev_, swapchain_, nullptr); swapchain_ = VK_NULL_HANDLE; }
    }
    // Render pass and pipelines for the window's format: kept when only its size changes.
    void DestroyTarget() {
        if (pipeScale_) { vkDestroyPipeline(dev_, pipeScale_, nullptr); pipeScale_ = VK_NULL_HANDLE; }
        if (pipeOverlay_) { vkDestroyPipeline(dev_, pipeOverlay_, nullptr); pipeOverlay_ = VK_NULL_HANDLE; }
        if (rpScale_) { vkDestroyRenderPass(dev_, rpScale_, nullptr); rpScale_ = VK_NULL_HANDLE; }
        format_ = VK_FORMAT_UNDEFINED;
    }
    bool CreateTarget(VkFormat format) {
        if (format == format_) return true;
        DestroyTarget();
        rpScale_ = RenderPass(format, true);
        if (!rpScale_) return false;
        pipeScale_ = Pipeline(rpScale_, layoutScale_, vsModule_, fsScaleModule_);
        pipeOverlay_ = Pipeline(rpScale_, layoutScale_, vsModule_, fsOverlayModule_, true);
        if (!pipeScale_ || !pipeOverlay_) return false;
        format_ = format;
        return true;
    }
    bool CreateSwapchain() {
        DestroyViews();
        VkSurfaceCapabilitiesKHR caps;
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &caps) != VK_SUCCESS) return false;
        RECT rc;
        GetClientRect(hwnd_, &rc);
        extent_ = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent : VkExtent2D{(uint32_t)rc.right, (uint32_t)rc.bottom};
        if (!extent_.width || !extent_.height) { DestroySwapchain(); return true; }   // minimized
        uint32_t nf = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &nf, nullptr);
        std::vector<VkSurfaceFormatKHR> fmts(nf);
        vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &nf, fmts.data());
        if (fmts.empty()) return false;
        const VkSurfaceFormatKHR fmt = PickSurfaceFormat(fmts);
        if (fmt.format != format_) LOG("Vulkan: format %d, color space %d, of %u", fmt.format, fmt.colorSpace, nf);
        uint32_t npm = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &npm, nullptr);
        std::vector<VkPresentModeKHR> pms(npm);
        vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &npm, pms.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        const VkPresentModeKHR best = whole_ ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR;
        if (!vsync_) for (auto pm : pms) if (pm == best || (mode == VK_PRESENT_MODE_FIFO_KHR && (pm == VK_PRESENT_MODE_MAILBOX_KHR || pm == VK_PRESENT_MODE_IMMEDIATE_KHR))) mode = pm;
        VkSwapchainCreateInfoKHR ci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface_;
        ci.minImageCount = std::max(caps.minImageCount, 2u);
        if (caps.maxImageCount && ci.minImageCount > caps.maxImageCount) ci.minImageCount = caps.maxImageCount;
        ci.imageFormat = fmt.format; ci.imageColorSpace = fmt.colorSpace; ci.imageExtent = extent_;
        ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; ci.presentMode = mode; ci.clipped = VK_TRUE;
        const VkSwapchainKHR old = ci.oldSwapchain = swapchain_;
        swapchain_ = VK_NULL_HANDLE;
        const VkResult made = vkCreateSwapchainKHR(dev_, &ci, nullptr, &swapchain_);
        if (old) vkDestroySwapchainKHR(dev_, old, nullptr);
        if (made != VK_SUCCESS) { LOG("Vulkan: swapchain creation failed %d", made); swapchain_ = VK_NULL_HANDLE; return false; }
        uint32_t ni = 0;
        vkGetSwapchainImagesKHR(dev_, swapchain_, &ni, nullptr);
        std::vector<VkImage> imgs(ni);
        vkGetSwapchainImagesKHR(dev_, swapchain_, &ni, imgs.data());
        if (!CreateTarget(fmt.format)) return false;
        VkSemaphoreCreateInfo smi = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (auto im : imgs) {
            VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = im; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt.format;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkImageView v = VK_NULL_HANDLE;
            if (vkCreateImageView(dev_, &vi, nullptr, &v) != VK_SUCCESS) return false;
            views_.push_back(v);
            VkFramebufferCreateInfo fi = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = rpScale_; fi.attachmentCount = 1; fi.pAttachments = &v;
            fi.width = extent_.width; fi.height = extent_.height; fi.layers = 1;
            VkFramebuffer fb = VK_NULL_HANDLE;
            if (vkCreateFramebuffer(dev_, &fi, nullptr, &fb) != VK_SUCCESS) return false;
            fbs_.push_back(fb);
            VkSemaphore s = VK_NULL_HANDLE;
            if (vkCreateSemaphore(dev_, &smi, nullptr, &s) != VK_SUCCESS) return false;
            renderSems_.push_back(s);
        }
        LOG("Vulkan: swapchain %ux%u, %u images, present mode %d", extent_.width, extent_.height, ni, (int)mode);
        return true;
    }

    HWND hwnd_ = nullptr;
    VkInstance inst_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps_ = {};
    uint32_t qfam_ = 0;
    VkDevice dev_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkCommandPool cmdPool_ = VK_NULL_HANDLE;
    static const int kInFlight = 2;
    VkCommandBuffer cmdBufs_[kInFlight] = {};
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkFence fence_[kInFlight] = {};
    VkSemaphore acquireSem_[kInFlight] = {};
    int cur_ = 0;
    bool loaded_ = false;              // all functions of the device are there
    bool acquired_ = false;            // image_ is ours to draw the next frame into
    uint32_t image_ = 0;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    bool idxValid_ = false, palValid_ = false, allDirty_ = true;
    std::vector<VkSemaphore> renderSems_;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkExtent2D extent_ = {0, 0};
    std::vector<VkImageView> views_;
    std::vector<VkFramebuffer> fbs_;
    VkSampler sampNearest_ = VK_NULL_HANDLE, sampLinear_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslPal_ = VK_NULL_HANDLE, dslScale_ = VK_NULL_HANDLE;
    VkPipelineLayout layoutPal_ = VK_NULL_HANDLE, layoutScale_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet setPal_ = VK_NULL_HANDLE, setScale_ = VK_NULL_HANDLE;
    VkRenderPass rpPal_ = VK_NULL_HANDLE, rpScale_ = VK_NULL_HANDLE;
    VkPipeline pipePal_ = VK_NULL_HANDLE, pipeScale_ = VK_NULL_HANDLE;
    VkShaderModule vsModule_ = VK_NULL_HANDLE, fsScaleModule_ = VK_NULL_HANDLE;
    Img idx_, pal_, frame_, ov_;
    VkPipeline pipeOverlay_ = VK_NULL_HANDLE;
    VkShaderModule fsOverlayModule_ = VK_NULL_HANDLE;
    VkDescriptorSet ovSet_ = VK_NULL_HANDLE;
    Upload ovStaging_[kInFlight];
    int ovW_ = 0, ovH_ = 0;
    bool ovValid_ = false;
    VkFramebuffer frameFb_ = VK_NULL_HANDLE;
    Upload staging_[kInFlight];
    std::vector<VkBufferImageCopy> copies_;
    VkDeviceSize palOffset_ = 0;
    int fw_ = 0, fh_ = 0;
    bool vsync_ = true, whole_ = false;
    ULONGLONG recreated_ = 0;
};

} // namespace

std::unique_ptr<Renderer> CreateVulkanRenderer() { return std::make_unique<VulkanRenderer>(); }

} // namespace swgbm

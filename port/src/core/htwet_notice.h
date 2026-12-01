/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_notice.h - w006: the small on-screen notice while wet shaders are made in the background (11-23 request:
 * show something while the shaders are made; a first-time player is puzzled by the FPS drop).
 * Drawn INTO the game picture at vkQueuePresentKHR (works in fullscreen): bottom-left, a dark box with
 * 「濡れのシェーダーを準備中 N」 / "Preparing wet shaders N" (N = background jobs left), while background work is pending and
 * only after three continuous seconds of pending work. Hidden as soon as the queue clears. How:
 *   - the text is drawn with GDI (gdi32 looked up, never loaded) on the DLL's worker thread into an 8-bit coverage mask, at most
 *     5 times a second;
 *   - at present: one command buffer per swapchain image: PRESENT_SRC -> TRANSFER_DST, vkCmdCopyBufferToImage of the box (pixels made
 *     on the CPU in the swapchain's format), back to PRESENT_SRC; submitted on the present queue waiting on the app's present
 *     semaphores, signalling our per-image semaphore, which the real present then waits on. A per-image fence guards reuse
 *     (a busy fence = no notice in that frame, never a wait).
 *   - formats: B8G8R8A8 / R8G8B8A8 (UNORM, SRGB), A2B10G10R10 / A2R10G10B10 (HDR10 PQ: dimmer values). Others: no notice.
 *   - the swapchain needs TRANSFER_DST: added in vkCreateSwapchainKHR when missing and the surface allows it (shadPS4 has it).
 *   - swapchain re-creation, destroy and vkDestroyDevice wait for our fences, then free our objects. A failed submit or
 *     VK_ERROR_DEVICE_LOST turns the notice off for the run (the app's present then goes down unchanged).
 * Nothing is done (pure pass-through) while the notice is not shown, or with INI notice = 0. */
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "htwet_layer.h"

typedef struct HtNtDev {
    VkDevice dev;
    VkPhysicalDevice phys;
    PFN_vkGetDeviceProcAddr gdpa;
    PFN_vkGetPhysicalDeviceMemoryProperties gpmp;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties gqfp;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR gsc;
} HtNtDev;

/* lang: 0 auto (Windows UI language), 1 en, 2 ja */
void nt_cfg(int on, int lang);
int nt_on(void);
void nt_device(const HtNtDev* d);
void nt_device_destroy(VkDevice dev);
void nt_queue(VkDevice dev, VkQueue q, uint32_t family);
/* vkCreateSwapchainKHR: *ci2 may get TRANSFER_DST added (returns 1 when the caller must use ci2) */
int nt_swapchain_ci(VkDevice dev, const VkSwapchainCreateInfoKHR* ci, VkSwapchainCreateInfoKHR* ci2);
void nt_swapchain_created(VkDevice dev, const VkSwapchainCreateInfoKHR* ci, VkSwapchainKHR sc);
void nt_swapchain_images(VkDevice dev, VkSwapchainKHR sc, uint32_t n, const VkImage* imgs);
void nt_swapchain_destroy(VkDevice dev, VkSwapchainKHR sc);
/* vkQueuePresentKHR */
VkResult nt_present(VkQueue q, const VkPresentInfoKHR* pi, PFN_vkQueuePresentKHR real);
/* worker tick (10 ms): pending = background jobs left */
void nt_tick(double now, int pending);
/* port_nvidia_fix F6 (2.0.0 NVIDIA / Intel fix): the one-time notice "Wet shaders do not match this GPU's shader form (see F1 > Ground
 * status)" (r4c: F3 on Lantern; ja: the same line in Japanese), about 10 s, once per run, only while the notice is on (INI notice = 1).
 * 1 = started now. */
int nt_mismatch_show(double now);
int nt_mismatch_shown(void);
void nt_mismatch_text(int ja, int lantern, wchar_t* o, int n); /* r4c: + lantern (1 = Lantern's F3, 0 = shadPS4's F1) */
void nt_text(char* o, int n);
/* r2h2 B: 1 = the present-time notice can draw now; *why = why not (or that it can) */
int nt_can_draw(const char** why);
typedef struct HtNtCounts { int32_t frames_drawn, frames_skipped_busy, frames_pass, renders, recreated, broken; double ms_max, ms_sum; int visible; } HtNtCounts;
void nt_counts(HtNtCounts* c);

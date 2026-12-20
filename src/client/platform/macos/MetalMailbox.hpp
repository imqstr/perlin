#pragma once

#include "MetalPresentation.hpp"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <dispatch/dispatch.h>

#include <memory>
#include <mutex>

namespace perlin::platform {
    // One outstanding nextDrawable per layer generation. Usually the next frame
    // renders directly into the prefetched drawable. Under compositor pressure
    // keep only the latest submitted image, never a backlog of old frames.
    class MetalMailbox {
        struct State {
            std::mutex mutex;
            id<CAMetalDrawable> ready = nil;
            id<MTLTexture> pending = nil;
            id<MTLTexture> spare = nil;
            bool fetching = false;
            bool cancelled = false;
        };

        std::shared_ptr<State> state;
        id<MTLTexture> rendering = nil;

        static void Fetch(std::shared_ptr<State> slot, CAMetalLayer* layer, id<MTLCommandQueue> queue) {
            // Capture the layer and queue, never the swapchain or its device wrapper.
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^{
              for (;;) {
                  @autoreleasepool {
                      id<CAMetalDrawable> drawable = [layer nextDrawable];
                      std::lock_guard lock(slot->mutex);
                      if (slot->cancelled)
                          return;
                      if (!drawable || !slot->pending) {
                          slot->ready = drawable;
                          slot->fetching = false;
                          return;
                      }
                      Copy(queue, slot->pending, drawable);
                      slot->spare = slot->pending;
                      slot->pending = nil;
                  }
              }
            });
        }

        // All writes and copies use the same Metal queue. Commit the copy before
        // recycling its source so that a later frame cannot overwrite it first.
        static void Copy(id<MTLCommandQueue> queue, id<MTLTexture> source, id<CAMetalDrawable> drawable) {
            id<MTLTexture> target = drawable.texture;
            if (source.width != target.width || source.height != target.height ||
                source.pixelFormat != target.pixelFormat)
                return;
            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            const MTLOrigin origin = MTLOriginMake(0, 0, 0);
            [blit copyFromTexture:source
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:origin
                       sourceSize:MTLSizeMake(source.width, source.height, 1)
                        toTexture:target
                 destinationSlice:0
                 destinationLevel:0
                destinationOrigin:origin];
            [blit endEncoding];
            Track(drawable);
            [cb presentDrawable:drawable];
            [cb commit];
        }

    public:
        static void Track(id<MTLDrawable> drawable) {
            if (@available(macOS 10.15.4, *)) {
                MetalPresentation::submitted.store(true, std::memory_order_relaxed);
                [drawable addPresentedHandler:^(id<MTLDrawable> frame) {
                  // Metal reports a zero timestamp for skipped drawables.
                  if (frame.presentedTime > 0)
                      MetalPresentation::displayed.fetch_add(1, std::memory_order_relaxed);
                }];
            }
        }

        ~MetalMailbox() {
            Reset();
        }

        void Reset() {
            if (state) {
                std::lock_guard lock(state->mutex);
                state->cancelled = true;
            }
            state.reset();
            rendering = nil;
        }

        id<MTLTexture> Acquire(CAMetalLayer* layer, NSUInteger width, NSUInteger height,
                               id<CAMetalDrawable> __strong& drawable) {
            if (!state)
                state = std::make_shared<State>();
            {
                std::lock_guard lock(state->mutex);
                drawable = state->ready;
                state->ready = nil;
                if (drawable) {
                    auto texture = drawable.texture;
                    if (texture.width == width && texture.height == height)
                        return texture;
                    drawable = nil;
                }
                if (!state->fetching) {
                    // First frame or a timed-out acquisition. Let the caller use
                    // normal acquisition so a hidden window cannot cause a spin.
                    state->pending = nil;
                    return nil;
                }
                rendering = state->spare;
                state->spare = nil;
            }
            if (!rendering) {
                auto* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:layer.pixelFormat
                                                                                width:width
                                                                               height:height
                                                                            mipmapped:NO];
                desc.storageMode = MTLStorageModePrivate;
                desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                rendering = [layer.device newTextureWithDescriptor:desc];
                if (!rendering)
                    Reset();
            }
            return rendering;
        }

        void Submitted(CAMetalLayer* layer, id<MTLCommandQueue> queue) {
            if (!state)
                return;
            std::lock_guard lock(state->mutex);
            if (rendering) {
                if (state->ready) {
                    // A drawable arrived while encoding this frame.
                    Copy(queue, rendering, state->ready);
                    state->ready = nil;
                    state->spare = rendering;
                } else {
                    state->spare = state->pending;
                    state->pending = rendering;
                }
                rendering = nil;
            }
            if (!state->fetching) {
                state->fetching = true;
                Fetch(state, layer, queue);
            }
        }
    };
}

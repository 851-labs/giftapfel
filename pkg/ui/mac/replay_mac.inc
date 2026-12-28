// The last frame once more, for an app that shows in a window of another process. Included by metal_mac.m.

// Draws the last frame again. The caller has a permit of `inflight`, which goes back in any case.
static bool replay_frame(UiMetal *m) {
    const UiLastFrame *f = &m->last_frame;
    @autoreleasepool {
        pthread_mutex_lock(&m->post_pass_mu);
        bool post_pass_on = m->post_pass_fn != NULL;
        pthread_mutex_unlock(&m->post_pass_mu);
        // The app in a pane may have begun to show wide color, or be done with it.
        m->last_frame.wide = frame_is_wide(m, f, post_pass_on);
        dispatch_semaphore_t sem = m->inflight;
        id<CAMetalDrawable> drawable = nil;
        id<MTLTexture> target = nil;
        uint32_t shared = 0u;
        if (m->share) {
            target = share_next(m, f->wide, &shared);
        } else {
            m->layer.presentsWithTransaction = NO;
            layer_widen(m->layer, f->wide);
            drawable = [m->layer nextDrawable];
            target = drawable.texture;
        }
        id<MTLCommandBuffer> cb = target ? [m->queue commandBuffer] : nil;
        if (!cb) {
            dispatch_semaphore_signal(sem);
            return false;
        }
        m->encode_ri = f->ri;
        m->encode_pending = true;
        bool ok = encode_frame_passes(m, cb, target, nil, false, f, post_pass_on);
        m->encode_pending = false;
        if (!ok) {
            dispatch_semaphore_signal(sem);
            return false;
        }
        dispatch_group_t slot_done = m->slot_done[f->ri];
        UiMetalAsyncState *state = m->async_state;
        uint32_t flags = f->glass_n ? UI_ASYNC_FAIL_GLASS : 0u;
        dispatch_group_enter(slot_done);
        [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
            if (done.status != MTLCommandBufferStatusCompleted && state) {
                atomic_fetch_or_explicit(&state->fail_bits, flags, memory_order_release);
            }
            dispatch_group_leave(slot_done);
            dispatch_semaphore_signal(sem);
        }];
        if (m->share) share_present(m, cb, shared);
        else [cb presentDrawable:drawable];
        [cb commit];
    }
    return true;
}

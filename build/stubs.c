/* stand-ins for the CIC's libraries, only used to link */
#define F(n) void n(void){}
#ifdef LIBC
F(_init_libc) F(exit) F(__set_fpscr) F(fopen) F(fprintf) F(fflush) F(fclose) F(fgets) F(sprintf) F(memset)
F(unlink) F(time) F(usleep) F(signal) F(open64) F(close) F(read) F(lseek64) F(devctl) F(__get_errno_ptr)
F(open) F(access) F(spawn) F(write) F(lseek) F(fsync) F(dlopen) F(dlsym)
F(sync) F(sysmgr_reboot) F(fcntl) F(alarm) F(clock_gettime) F(setprio) F(rename) F(memcpy)
F(getppid) F(kill) F(ClockId) F(ClockTime) F(stat)
char **environ;
#endif
#ifdef LIBSOCKET
F(socket) F(connect) F(send) F(recv)
#endif
#ifdef LIBGF
F(gf_dev_attach) F(gf_dev_detach) F(gf_dev_select_zone) F(gf_display_attach) F(gf_display_detach)
F(gf_display_get_layer_order) F(gf_display_set_layer_order) F(gf_layer_attach) F(gf_layer_detach) F(gf_layer_query_state)
F(gf_layer_enable) F(gf_layer_disable) F(gf_layer_set_surfaces) F(gf_layer_set_src_viewport) F(gf_layer_set_dst_viewport)
F(gf_layer_set_blending) F(gf_layer_set_chroma) F(gf_layer_update) F(gf_surface_create_layer) F(gf_surface_free)
F(gf_context_create) F(gf_context_free) F(gf_context_set_surface) F(gf_context_set_fgcolor)
F(gf_draw_begin) F(gf_draw_end) F(gf_draw_flush) F(gf_draw_rect)
#endif

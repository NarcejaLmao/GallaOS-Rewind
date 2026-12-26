/* Host test: renders through the real blit path into a fake 720x960 panel, then
 * writes the picture as the user would see it. usage: render <menu.ppm> <confirm.ppm> */
#define main xenon_main
#include "../package/xenon-rewind/src/xenon-ui.c"
#undef main
#include <assert.h>

int main(int argc, char **argv)
{
	enum { W = 720, H = 960 };
	static Uint32 fb[W * H];
	assert(argc == 3 && !ui_init());
	fb_w = W; fb_h = H; fb_stride = W * 4; fb_len = sizeof(fb);
	fb_map = (Uint8 *)fb; fb_shadow = malloc(sizeof(fb)); rot = ROT_CCW;
	batt_pct = 80;
	for (int s = 1; s <= 2; s++) {
		for (int i = 0; i < 60; i++) draw_frame(1 / 30.f, i / 30.f, i * 33);
		present();
		FILE *f = fopen(argv[s], "wb");
		fprintf(f, "P6 960 720 255\n");
		for (int uy = 0; uy < 720; uy++)
			for (int ux = 0; ux < 960; ux++) {          /* panel turned back upright */
				Uint32 p = fb[(H - 1 - ux) * W + uy];
				fputc(p >> 16 & 255, f); fputc(p >> 8 & 255, f); fputc(p & 255, f);
			}
		fclose(f);
		if (s == 1) {                                    /* open and close both menus */
			assert(!handle(A_OK) && page == E_GAMES);
			handle(A_BACK); handle(A_RIGHT);
			assert(!handle(A_OK) && page == E_SETTINGS);
			handle(A_BACK); handle(A_RIGHT);
			assert(page == -1 && !handle(A_OK) && confirm == E_RESTART);
		}
	}
	assert(handle(A_OK));                                   /* a second A confirms */
	assert(!handle(A_BACK) && confirm == -1);
	handle(A_RIGHT); assert(sel == E_POWEROFF);
	handle(A_RIGHT); assert(sel == E_GAMES);
	handle(A_POWER); assert(confirm == E_POWEROFF);
	assert(code_to_action(0x131) == A_OK && code_to_action(0x130) == A_BACK);
	puts("ok");
	return 0;
}

/* Host test: renders through the real blit path into a fake 720x960 panel, then
 * writes the picture as the user would see it. usage: render <menu.ppm> <games.ppm> <confirm.ppm> */
#define main xenon_main
#include "../package/xenon-rewind/src/xenon-ui.c"
#undef main
#include <assert.h>

int main(int argc, char **argv)
{
	enum { W = 720, H = 960 };
	static Uint32 fb[W * H];
	assert(argc == 4 && !ui_init());
	fb_w = W; fb_h = H; fb_stride = W * 4; fb_len = sizeof(fb);
	fb_map = (Uint8 *)fb; fb_shadow = malloc(sizeof(fb)); rot = ROT_CCW;
	batt_pct = 80;
	char dir[] = "/tmp/gamesXXXXXX", path[64];
	assert(mkdtemp(dir));
	const char *files[] = { "Snake.sh", "blocks.SH", "notes.txt" };
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
		fclose(fopen(path, "w"));
	}
	games_dir = dir;
	for (int s = 1; s <= 3; s++) {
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
		if (s == 1) assert(!handle(A_OK) && in_games && ngames == 2);    /* opens Games */
		if (s == 2) {
			assert(!strcmp(games[0], "blocks.SH") && handle(A_OK));  /* A plays */
			handle(A_DOWN); assert(gsel == 1);
			handle(A_DOWN); assert(gsel == 0);
			handle(A_BACK); assert(!in_games);
			handle(A_RIGHT); assert(sel == E_RESTART && !handle(A_OK) && confirm == E_RESTART);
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

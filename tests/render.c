/* Host test: renders through the real blit path into a fake 720x960 panel, then
 * writes the picture as the user would see it. usage: render <menu.ppm> <confirm.ppm> <games.ppm> */
#define main xenon_main
#include "../package/xenon-rewind/src/xenon-ui.c"
#undef main
#include <assert.h>

static int held(void) { return 1; }

static void write_art(const char *name, int w, int h)
{
	char p[PATH_MAX];
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
	assert(s);
	SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 0, 160, 255));
	snprintf(p, sizeof(p), "%s/%s", art_dir, name);
	assert(!SDL_SaveBMP(s, p));
	SDL_FreeSurface(s);
}

static void dump(const char *path, const Uint32 *fb, int W, int H)
{
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6 960 720 255\n");
	for (int uy = 0; uy < 720; uy++)
		for (int ux = 0; ux < 960; ux++) {          /* panel turned back upright */
			Uint32 p = fb[(H - 1 - ux) * W + uy];
			fputc(p >> 16 & 255, f); fputc(p >> 8 & 255, f); fputc(p & 255, f);
		}
	fclose(f);
	(void)W;
}

static void put(const char *dir, const char *attr, const char *val)
{
	char p[PATH_MAX];
	snprintf(p, sizeof(p), "%s/battery/%s", dir, attr);
	FILE *f = fopen(p, "w");
	assert(f);
	fputs(val, f);
	fclose(f);
}

static Uint32 clk;
static int sample_after(Uint32 ms) { clk += ms; batt_next = 0; update_battery(clk); return batt_pct; }
static int sample(void) { return sample_after(5000); }
static int fresh(void) { batt_pct = -1; batt_chg = 0; return sample(); }

static void test_battery(void)
{
	char dir[] = "/tmp/psXXXXXX", p[PATH_MAX];
	assert(mkdtemp(dir));
	snprintf(p, sizeof(p), "%s/battery", dir);
	assert(!mkdir(p, 0700));
	power_root = dir;
	assert(voltage_pct(3000000) == 0 && voltage_pct(3878000) == 50 && voltage_pct(4300000) == 100);
	put(dir, "type", "Battery\n");
	put(dir, "status", "Discharging\n");
	put(dir, "capacity", "12\n");
	assert(fresh() == 12);                  /* no voltage: kernel's figure */
	put(dir, "voltage_avg", "3787000\n");
	put(dir, "current_avg", "-1000000\n");  /* 91 mV of sag */
	assert(fresh() == 50);
	put(dir, "voltage_avg", "3830000\n");   /* a little higher: held */
	assert(sample() == 50);
	put(dir, "voltage_avg", "3600000\n");   /* lower: 1% at a time */
	assert(sample() == 49);
	assert(sample_after(1000) == 49);       /* and only every 5 s */
	put(dir, "voltage_avg", "3787000\n");
	assert(fresh() == 50);
	put(dir, "voltage_avg", "3600000\n");
	for (int i = 0; i < 8; i++) sample();
	assert(batt_pct <= 44);
	put(dir, "voltage_avg", "3787000\n");  /* the dip passes: recovers */
	for (int i = 0; i < 60; i++) sample();
	assert(batt_pct >= 48);
	assert(fresh() == 50);

	/* plugging in shows at once, without the voltage jump */
	put(dir, "charge_full_design", "4000000\n");
	put(dir, "charge_now", "1000000\n");
	put(dir, "status", "Charging\n");
	put(dir, "voltage_avg", "4300000\n");
	put(dir, "current_avg", "1500000\n");
	assert(sample_after(500) == 50 && batt_chg);
	put(dir, "charge_now", "1080000\n");    /* 2% more charge */
	assert(sample() == 51);
	assert(sample() == 52);
	assert(sample() == 52);
	put(dir, "charge_now", "900000\n");     /* counter reset: never falls */
	assert(sample() == 52);
	put(dir, "charge_now", "1400000\n");
	assert(sample_after(60000) == 60);      /* back from a game: up to date */
	put(dir, "status", "Full\n");
	assert(sample() == 100 && !batt_chg);

	/* no charge counter: voltage, never 100 until full */
	char q[PATH_MAX + 32];
	snprintf(q, sizeof(q), "%s/battery/charge_now", dir);
	assert(!unlink(q));
	put(dir, "status", "Charging\n");
	assert(fresh() == 99 && batt_chg);
}

int main(int argc, char **argv)
{
	enum { W = 720, H = 960 };
	static Uint32 fb[W * H];
	assert(argc == 4 && !ui_init());
	/* boot logo: stays 3 s from its first showing */
	const char *stamp = getenv("STAMP");
	long long t0 = mono_ms();
	splash_wait(stamp); assert(mono_ms() - t0 < 500);       /* no logo, no wait */
	splash_mark(stamp); t0 = mono_ms();
	usleep(1000000); splash_mark(stamp);
	splash_wait(stamp); assert(mono_ms() - t0 >= 2990 && mono_ms() - t0 < 3500);
	t0 = mono_ms(); splash_wait(stamp); assert(mono_ms() - t0 < 500);
	fb_w = W; fb_h = H; fb_stride = W * 4; fb_len = sizeof(fb);
	fb_map = (Uint8 *)fb; fb_shadow = malloc(sizeof(fb)); rot = ROT_CCW;
	test_battery();
	char fav_path[] = "/tmp/favXXXXXX", hist_path[] = "/tmp/histXXXXXX";
	close(mkstemp(fav_path)); close(mkstemp(hist_path));
	favs.path = fav_path; history.path = hist_path;
	batt_pct = 80;
	for (int s = 1; s <= 2; s++) {
		for (int i = 0; i < 60; i++) draw_frame(1 / 30.f, i / 30.f, i * 33);
		present();
		dump(argv[s], fb, W, H);
		if (s == 1) {                                    /* open and close both menus */
			rom_root = "/nonexistent";                       /* no games: no system to open */
			assert(!handle(A_OK) && page == E_GAMES && !nroms);
			handle(A_OK); assert(!in_list && !launch);
			handle(A_BACK);
			rom_root = getenv("ROMS");
			assert(!handle(A_OK) && page == E_GAMES && !in_list);
			handle(A_OK); assert(in_list && nroms == 2 && !launch);     /* only roms are listed */
			/* artwork: none, then named after the file or just the game */
			art_root = getenv("ART");
			scan_roms();                            /* picks up the new art folder */
			load_art(); assert(!art);
			write_art("another.NES.bmp", 200, 400); drop_art();
			load_art(); assert(art && art->w == ART_BOX / 2 && art->h == ART_BOX);
			write_art("Test Game (USA).bmp", 448, 224);
			handle(A_DOWN); assert(rom_sel == 1);
			load_art(); assert(art && art->w == ART_BOX && art->h == ART_BOX / 2);
			handle(A_DOWN); assert(rom_sel == 0);
			handle(A_UP); assert(rom_sel == 1);
			handle(A_OK); assert(launch);
			runner = getenv("RUN_OK"); assert(!run_game());
			runner = getenv("RUN_FAIL"); assert(run_game());
			/* force quit: a polite game, then one that ignores SIGTERM */
			quit_held = held; game_proc = "fakearch";
			for (int i = 0; i < 2; i++) {
				runner = getenv(i ? "RUN_STUCK" : "RUN_HANG");
				Uint32 t0 = SDL_GetTicks();
				assert(!run_game() && SDL_GetTicks() - t0 < 5000);
			}
			quit_held = menu_start_held; assert(!menu_start_held());
			assert(code_to_action(KEY_VOLUMEUP) == A_VOLUP && code_to_action(KEY_VOLUMEDOWN) == A_VOLDOWN);
			assert(with_menu(BTN_DPAD_UP, 1) == KEY_VOLUMEUP && with_menu(BTN_DPAD_DOWN, 1) == KEY_VOLUMEDOWN);
			assert(with_menu(BTN_DPAD_UP, 0) == BTN_DPAD_UP && with_menu(BTN_START, 1) == BTN_START);
			assert(volume_key(A_VOLUP) && volume_key(A_VOLDOWN) && !volume_key(A_OK));
			launch = 0;
			present();
			draw_frame(1 / 30.f, 2.f, 2000);
			present();
			dump(argv[3], fb, W, H);
			handle(A_BACK); assert(!in_list && page == E_GAMES);
			/* the other systems: each lists only its own kinds of file */
			assert(sys == 0 && has_games[1] && has_games[2] && has_games[3] && has_games[4] && has_games[5] && has_games[6]);
			handle(A_DOWN); assert(sys == 1 && nroms == 2 && strstr(rom_dir, "/GB"));
			handle(A_DOWN); assert(sys == 2 && nroms == 1 && strstr(art_dir, "/GBC"));
			handle(A_DOWN); assert(sys == 3 && nroms == 1 && strstr(rom_dir, "/GBA"));
			handle(A_DOWN); assert(sys == 4 && nroms == 1 && strstr(rom_dir, "/SNES"));
			handle(A_DOWN); assert(sys == 5 && nroms == 1 && strstr(rom_dir, "/VB"));
			handle(A_DOWN); assert(sys == 6 && nroms == 1 && strstr(rom_dir, "/PSX"));
			handle(A_DOWN); assert(sys == 6);
			handle(A_UP); handle(A_UP); handle(A_UP); handle(A_UP); handle(A_UP); handle(A_UP); assert(sys == 0 && nroms == 2 && rom_sel == 1);
			handle(A_BACK);
			/* favorites: Y adds, the list opens it, Y again removes it */
			assert(code_to_action(BTN_WEST) == A_FAV);
			handle(A_OK); handle(A_OK); assert(in_list && rom_sel == 1);
			handle(A_FAV); assert(favs.n == 1 && !strncmp(favs.key[0], "NES/", 4));
			handle(A_BACK); handle(A_BACK);
			handle(A_RIGHT); handle(A_OK); assert(page == E_FAVS && nroms == 1);
			handle(A_OK); assert(launch); launch = 0;
			draw_frame(1 / 30.f, 2.f, 2000);
			handle(A_FAV); assert(!nroms && !favs.n);
			draw_frame(1 / 30.f, 2.f, 2000);
			handle(A_OK); assert(!launch);
			/* history: newest first, each game once */
			handle(A_BACK); handle(A_RIGHT); handle(A_OK);
			assert(page == E_HISTORY && nroms == 1);        /* played above */
			handle(A_BACK); sel = E_GAMES; handle(A_OK); handle(A_OK);
			assert(rom_sel == 1);                           /* place kept */
			handle(A_DOWN); runner = getenv("RUN_OK"); assert(!run_game());
			handle(A_BACK); handle(A_BACK); sel = E_HISTORY; handle(A_OK);
			assert(nroms == 2 && !strcmp(roms[0]->d_name, "another.NES"));
			handle(A_DOWN); assert(!run_game());
			assert(rom_sel == 0 && nroms == 2 && !strcmp(roms[1]->d_name, "another.NES"));
			handle(A_BACK); sel = E_HISTORY; handle(A_RIGHT);
			/* Applications: RetroArch opens without joining History, B goes back */
			assert(sel == E_APPS && !handle(A_OK) && page == E_APPS);
			draw_frame(1 / 30.f, 2.f, 2000);
			present(); dump("/tmp/apps.ppm", fb, W, H);
			handle(A_OK); assert(page == E_APPS && launch); launch = 0;
			int played = history.n;
			runner = getenv("RUN_OK"); assert(!run_game() && history.n == played);
			handle(A_BACK); assert(page == -1);
			draw_frame(1 / 30.f, 2.f, 2000);
			present(); dump("/tmp/main.ppm", fb, W, H);
			/* up and down switch between the two rows */
			sel = E_APPS; handle(A_DOWN); assert(sel == E_POWEROFF);
			handle(A_UP); assert(sel == E_HISTORY);
			sel = E_APPS; handle(A_RIGHT);
			assert(!handle(A_OK) && page == E_SETTINGS);
			/* General > joystick LEDs: applied and remembered */
			char dev[] = "/tmp/ledXXXXXX", conf[] = "/tmp/ledcfgXXXXXX", got[8] = "";
			close(mkstemp(dev)); close(mkstemp(conf));
			led_dev = dev; led_file = conf;
			handle(A_OK); assert(group == G_GENERAL && leds_on);
			handle(A_DOWN); handle(A_OK); assert(!leds_on);
			FILE *lf = fopen(dev, "r");
			assert(lf && fgets(got, sizeof(got), lf) && !strcmp(got, "off"));
			fclose(lf);
			leds_on = 1; load_leds(); assert(!leds_on);
			draw_frame(1 / 30.f, 2.f, 2000);
			present(); dump("/tmp/settings.ppm", fb, W, H);
			/* General > time zone: picked from the list, applied and remembered */
			char zone[] = "/tmp/tzXXXXXX";
			close(mkstemp(zone)); tz_file = zone;
			handle(A_UP); handle(A_OK); assert(tz_open && tz_count > 300 && !leds_on);
			handle(A_LEFT); assert(!strncmp(tz_list[tz_sel], "Pacific/", 8));
			while (tz_sel > 0 && strcmp(tz_list[tz_sel], "America/Halifax")) handle(A_UP);
			draw_frame(1 / 30.f, 2.f, 2000); present(); dump("/tmp/tzlist.ppm", fb, W, H);
			handle(A_OK); assert(!tz_open && !strcmp(getenv("TZ"), ":America/Halifax"));
			strcpy(tz_name, "UTC"); load_tz(); assert(!strcmp(tz_name, "America/Halifax"));
			draw_frame(1 / 30.f, 2.f, 2000); present(); dump("/tmp/general.ppm", fb, W, H);
			unlink(zone);
			handle(A_BACK); assert(page == E_SETTINGS && group < 0);
			/* Customizability: the colour row only for single-colour modes */
			leds_on = 1; handle(A_DOWN); handle(A_OK);
			assert(group == G_CUSTOM && led_mode == M_RAINBOW);
			/* rainbow: brightness sits under the mode and dims every channel */
			char leds[] = "/tmp/ledsXXXXXX", one[64], dim[80], val[8] = "";
			assert(mkdtemp(leds));
			snprintf(one, sizeof(one), "%s/awinic1", leds);
			snprintf(dim, sizeof(dim), "%s/dim", one);
			assert(!mkdir(one, 0700));
			led_class = leds;
			handle(A_DOWN); assert(set_row == 2);
			handle(A_LEFT); assert(led_bright == 90 && !strcmp(led_sent, "flow"));
			FILE *df = fopen(dim, "r");
			assert(df && fgets(val, sizeof(val), df) && !strcmp(val, "34"));
			fclose(df);
			handle(A_RIGHT); assert(led_bright == 100);
			df = fopen(dim, "r");
			assert(df && fgets(val, sizeof(val), df) && !strcmp(val, "auto"));
			fclose(df);
			handle(A_UP); assert(set_row == 0);
			unlink(dim); rmdir(one); rmdir(leds);
			handle(A_RIGHT); handle(A_DOWN); handle(A_RIGHT);
			assert(led_mode == M_SOLID && set_row == 1 && !strcmp(led_sent, "00ff00"));
			handle(A_UP); handle(A_RIGHT); assert(led_mode == M_BLINK);
			update_leds(0);    assert(!strcmp(led_sent, "00ff00"));
			update_leds(1000); assert(!strcmp(led_sent, "000000"));
			handle(A_RIGHT); update_leds(2000); assert(led_mode == M_BREATHE && !strcmp(led_sent, "00ff00"));
			led_mode = led_color = 0; load_leds(); assert(led_mode == M_BREATHE && led_color == 1);
			/* brightness: third row, wraps, dims the colour and is remembered */
			handle(A_RIGHT); handle(A_RIGHT); assert(led_mode == M_SOLID);
			handle(A_DOWN); handle(A_DOWN); handle(A_DOWN); assert(set_row == 2 && led_bright == 100);
			handle(A_RIGHT); assert(led_bright == 10 && !strcmp(led_sent, "001900"));
			handle(A_LEFT); handle(A_LEFT); assert(led_bright == 90 && !strcmp(led_sent, "00e500"));
			led_bright = 100; load_leds(); assert(led_bright == 90);
			draw_frame(1 / 30.f, 2.f, 2000);
			present(); dump("/tmp/custom.ppm", fb, W, H);
			handle(A_BACK); handle(A_UP); assert(group_sel == 0);
			unlink(dev); unlink(conf);
			char rel[] = "/tmp/osrelXXXXXX";
			FILE *rf = fdopen(mkstemp(rel), "w");
			fputs("NAME=Buildroot\nVERSION=2025.02-gabc\nVERSION_ID=2025.02\n", rf);
			fclose(rf); os_release = rel;
			handle(A_DOWN); handle(A_DOWN); handle(A_OK);
			assert(group == G_INFO && !strcmp(buildroot_ver, "2025.02"));
			draw_frame(1 / 30.f, 2.f, 2000);
			present(); dump("/tmp/info.ppm", fb, W, H);
			show_message("Powering off..."); dump("/tmp/message.ppm", fb, W, H);
			/* the CPU zone is picked by its type, whatever its number */
			char th[] = "/tmp/thermXXXXXX", tp[64];
			assert(mkdtemp(th));
			const char *files[][2] = { { "thermal_zone0", "gpu-thermal\n" }, { "thermal_zone1", "cpu-thermal\n" } };
			for (int i = 0; i < 2; i++) {
				snprintf(tp, sizeof(tp), "%s/%s", th, files[i][0]); assert(!mkdir(tp, 0700));
				snprintf(tp, sizeof(tp), "%s/%s/type", th, files[i][0]);
				FILE *t = fopen(tp, "w"); fputs(files[i][1], t); fclose(t);
				snprintf(tp, sizeof(tp), "%s/%s/temp", th, files[i][0]);
				t = fopen(tp, "w"); fputs(i ? "47600\n" : "90000\n", t); fclose(t);
			}
			thermal_dir = th;
			SDL_Delay(1100);                        /* past the one-second cache */
			assert(!strcmp(temperature_text(), "48 C"));
			/* the d-pad moves down the rows, scrolls, and stops at both ends */
			for (int i = 0; i < NINFO + 2; i++) handle(A_DOWN);
			assert(info_sel == NINFO - 1);
			assert(info_top == (NINFO > INFO_SHOWN ? NINFO - INFO_SHOWN : 0));
			for (int i = 0; i < NINFO + 2; i++) handle(A_UP);
			assert(info_sel == 0 && info_top == 0);
			handle(A_BACK); assert(page == E_SETTINGS && group < 0);
			unlink(rel);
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

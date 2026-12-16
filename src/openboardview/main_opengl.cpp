/**
 * OpenBoardView
 *
 * Copyright inflex 2016 (Paul Daniels)
 * Copyright chloridite 2016
 *
 * https://github.com/OpenBoardView/OpenBoardView
 *
 */

#include "platform.h" // Should be kept first
#include "utils.h"
#include "version.h"

#include "BoardView.h"
#include "history.h"

#include "confparse.h"
#include "resource.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <memory>
#include <cstdio>
#include <cmath>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <thread>
#ifndef _MSC_VER
#include <unistd.h>
#endif

// Rendering stuff
#include "Renderers/Renderers.h"
#include "GUI/DPI.h"
#include "GUI/Fonts.h"

#include "filesystem_impl.h"

// Handling of DDE command line argument for PDFBridge
#ifdef _WIN32
#include "PDFBridge/PDFBridgeSumatra.h"
#endif
#ifdef __APPLE__
#include "osx.h" // configureMenuBar()
#endif

struct globals {
	char *input_file = nullptr;
	char *config_file = nullptr;
	bool slowCPU = false;
	int width = 0;
	int height = 0;
	int dpi = 0;
	float font_size = 0.0f;
	bool debug = false;
	Renderers::Renderer renderer = Renderers::Renderer::DEFAULT;
#ifdef _WIN32
	char *pdfBridgePdfPath = nullptr;
	char *pdfBridgeSearchStr = nullptr;
#endif
};

static SDL_Window *window      = nullptr;

char help[] =
    " [-h] [-V] [-l] [-c <config file>] [-i <intput file>] [-x <width>] [-y <height>] [-z <fontsize>] [-p <dpi>] [-r <renderer>] [-d]\n\
	-h : This help\n\
	-V : Version information\n\
	-l : slow CPU mode, disables AA and other items to try provide more FPS\n\
	-c <config file> : alternative configuration file (default is ~/.config/" OBV_NAME
    "/obv.conf)\n\
	-i <input file> : board file to load\n\
	-x <width> : Set window width\n\
	-y <height> : Set window height\n\
	-z <pixels> : Set font size\n\
	-p <dpi> : Set the dpi\n\
	-r <renderer> : Set the renderer [ OPENGL1 = 1; OPENGL3 = 2; OPENGLES2 = 3 ]\n\
	-d : Debug mode\n\
";

int parse_parameters(int argc, char **argv, struct globals *g) {
	int param;

	/**
	 * Decode the input parameters.
	 * Yes, I know, I should do this using gnu params etc.
	 */
	for (param = 1; param < argc; param++) {
		char *p = argv[param];

		// macOS quirk: Ignore psn_* parameter passed by launchd
		if (strncmp(p, "-psn_", 5) == 0) {
			continue;
		}

		if (strcmp(p, "-h") == 0) {
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "%s %s", argv[0], help);
			exit(0);
		}

		if (strcmp(p, "-V") == 0) {
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OFBV-BUILD: %s %s\n", OBV_BUILD, __DATE__ " " __TIME__);
			exit(0);
		}

		if (strcmp(p, "-c") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->config_file = argv[param];
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -c <config>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-i") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->input_file = argv[param];
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -i <input file>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-x") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->width = strtol(argv[param], NULL, 10);
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -x <window width>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-y") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->height = strtol(argv[param], NULL, 10);
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -y <window height>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-z") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->font_size = strtof(argv[param], NULL);
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -z <font size>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-p") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->dpi = strtof(argv[param], NULL);
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -p <dpi>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-r") == 0) {
			param++;
			if ((param < argc)&&(argv[param][0] != '-')) {
				g->renderer = Renderers::get(atoi(argv[param]));
			} else {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for -r <render engine>\n\n%s %s", argv[0], help );
				exit(1);
			}

		} else if (strcmp(p, "-l") == 0) {
			g->slowCPU = true;

		} else if (strcmp(p, "-d") == 0) {
			g->debug = true;
#ifdef _WIN32
		} else if (!strncmp(p, "--reversesearch", 15)) {
			// Handling of DDE command for PDFBridge
			if ((argc - param - 1 < 2) || (argv[param + 1][0] == '-') || (argv[param + 2][0] == '-')) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Not enough paramters for --reversesearch <PDF path> <search string>\n\n%s %s", argv[0], help );
				exit(1);
			}

			g->pdfBridgePdfPath = argv[param + 1];
			g->pdfBridgeSearchStr = argv[param + 2];

			param += 2;
#endif
		} else if (argc == 2) {
			/*
			 * When we're using file-associations, the OS usually just
			 * passes the filename to be loaded as the single initial
			 * parameter, so in this special case situation we try to
			 * load it.
			 */
			g->input_file = argv[1];
			return 0;
		} else {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Unknown parameter '%s'\n\n%s %s", p, argv[0], help);
			exit(1);
		}
	}


	return 0;
}

void cleanupAndExit(int c) {
	if (window) SDL_DestroyWindow(window);
	SDL_Quit();
	exit(c);
}

static void obv_file_log_output(void *userdata, int category, SDL_LogPriority priority, const char *message) {
	const char *path = static_cast<const char *>(userdata);
	if (!path || !message) return;
	FILE *fp = fopen(path, "ab");
	if (!fp) return;
	fprintf(fp, "%s\r\n", message);
	fclose(fp);
}

int main(int argc, char **argv) {
	uint8_t sleepout;
	std::string configDir;
	globals g; // because some things we have to store *before* we load the config file in BoardView app.obvconf
	BoardView app{};

	SDL_LogSetAllPriority(SDL_LOG_PRIORITY_INFO);

	// Print version information
	SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "%s %s", OBV_NAME, OBV_VERSION);
	SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "%s", OBV_BUILD);

#if SDL_VERSION_ATLEAST(2, 24, 0)
	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "system");
#endif

	/*
	 * Parse the parameters first up, store the results in the global struct.
	 *
	 * This does mean a little more redundancy between the OS builds but not
	 * as bad as it was before.
	 *
	 */
	parse_parameters(argc, argv, &g);
	SDL_Log("FZDIAG: command-line parsing complete; argc=%d input_file=%s", argc, g.input_file ? g.input_file : "(none)");

	app.debug = g.debug;

	// Log all messages
	if (app.debug) {
		SDL_LogSetAllPriority(SDL_LOG_PRIORITY_VERBOSE);
	}

	// Setup SDL
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error: %s\n", SDL_GetError());
		return -1;
	}

	// FZ investigation: persist startup diagnostics for GUI-subsystem builds.
	static char diagnostic_log_path[1024] = {0};
	char *diagnostic_dir = SDL_GetPrefPath("OpenBoardView", "FZDiagnostics");
	if (diagnostic_dir) {
		snprintf(diagnostic_log_path, sizeof(diagnostic_log_path), "%sopenboardview_debug.log", diagnostic_dir);
		SDL_free(diagnostic_dir);
		SDL_LogSetOutputFunction(obv_file_log_output, diagnostic_log_path);
	}
	SDL_Log("FZDIAG: startup reached after SDL_Init");

#ifdef __APPLE__
	// Add some menu items to system and dock menu bar on macOS
	configureMenuBar();
#endif

#if SDL_VERSION_ATLEAST(2, 0, 10)
	// Enable touch gestures on multi-touch touchpads
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
#endif

	// Load the configuration file
	configDir = get_user_dir(UserDir::Config);
	if (!configDir.empty()) {
		SDL_Log("FZDIAG: loading config: %s", (configDir + "obv.conf").c_str());
		app.obvconfig.Load(configDir + "obv.conf", true);
		SDL_Log("FZDIAG: config load complete");
	}

	// Load file history
	std::string dataDir = get_user_dir(UserDir::Data);
	if (!dataDir.empty()) {
		app.fhistory.Set_filename(dataDir + "obv.history");
		app.fhistory.Load();
	}

	// If we've chosen to override the normally found config.
	if (g.config_file) app.obvconfig.Load(g.config_file, true);

#ifdef _WIN32
	// Run PDF reverse search command if called with --reversesearch
	if (g.pdfBridgePdfPath != nullptr && g.pdfBridgeSearchStr != nullptr) {
		PDFBridgeSumatra &pdfBrdigeSumatra = PDFBridgeSumatra::GetInstance(app.obvconfig);
		if (!pdfBrdigeSumatra.ReverseSearch(g.pdfBridgePdfPath, g.pdfBridgeSearchStr)) {
			return 2;
		} else {
			return 0;
		}
	}
#endif

	// Apply the slowCPU flag if required.
	app.config.slowCPU = g.slowCPU;

	if (g.width == 0) g.width   = app.config.windowX;
	if (g.height == 0) g.height = app.config.windowY;

	if (g.renderer == Renderers::Renderer::DEFAULT) {
		g.renderer = Renderers::get(app.obvconfig.ParseInt("renderer", static_cast<int>(Renderers::Preferred)));
	}

	float main_scale = ImGuiRendererSDL::getDisplayScale();
	setDisplayScale(main_scale);

	int window_width = g.width * main_scale;
	int window_height = g.height * main_scale;

	// Cap window width/height to maximum usable screen area to prevent e.g., out-of-screen titlebar in case of low resolution/high scale
	SDL_Rect window_bounds{};

	if (SDL_GetDisplayUsableBounds(0, &window_bounds) != 0) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error: %s\n", SDL_GetError());
	} else {
		window_width = std::min(window_width, window_bounds.w);
		window_height = std::min(window_height, window_bounds.h);
	}

	// Needs to be done before initializing the renderer or using any of ImGui stuff
	ImGui::CreateContext();

	// Setup renderer
	bool initialized = Renderers::initBestRenderer(g.renderer);
	SDL_Log("FZDIAG: renderer initialization result=%d", initialized ? 1 : 0);
	if (!initialized) {
		SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s", "No renderer not available. Exiting.");
		cleanupAndExit(1);
	}

	SDL_Window *window = Renderers::current->getWindow();

	if (window == NULL) {
		cleanupAndExit(1);
	}

	SDL_SetWindowTitle(window, OBV_NAME " " OBV_VERSION);
	SDL_SetWindowSize(window, window_width, window_height);

	SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

	// SDL disables screen saver by default which doesn't make sense for us.
	SDL_EnableScreenSaver();

	ImGuiIO &io    = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable ImGui's keyboard navigation
	io.IniFilename = NULL;
	//	io.Fonts->AddFontDefault();

	// Apply system display scale factor to ImGui
	ImGuiStyle& style = ImGui::GetStyle();
	style.ScaleAllSizes(main_scale);        // Bake a fixed style scale. (until we have a solution for dynamic style scaling, changing this requires resetting Style + calling this again)
	style.FontScaleDpi = main_scale;        // Set initial font scale. (using io.ConfigDpiScaleFonts=true makes this unnecessary. We leave both here for documentation purpose)

	// Main loop
	SDL_Log("FZDIAG: entering main loop");
	bool done             = false;
	bool preload_required = false;

	if (g.dpi > 0) setDPI(g.dpi);

	// Now that the configuration file is loaded in to BoardView, parse its settings.
	SDL_Log("FZDIAG: entering ConfigParse");
	app.ConfigParse();
	SDL_Log("FZDIAG: ConfigParse complete");

	// Preset some workable sizes
	app.m_board_surface.x = g.width;
	app.m_board_surface.y = g.height;
	if (app.config.showInfoPanel) app.m_board_surface.x -= app.m_info_surface.x;
	if (app.m_board_surface.x <= 0.0f) {
		app.m_board_surface.x = g.width * 0.66f;
		app.m_info_surface.x = g.width - app.m_board_surface.x;
	}

	if (g.font_size > 0.0) app.config.fontSize = g.font_size;

	SDL_Log("FZDIAG: before Fonts::load; configured font=%s", app.config.fontName.c_str());
	Fonts fonts;
	std::string loadedFontName = fonts.load(app.config.fontName);
	SDL_Log("FZDIAG: immediately after Fonts::load; name=%s", loadedFontName.empty() ? "(none)" : loadedFontName.c_str());
	if (!loadedFontName.empty()) { // Overwrite saved font name by the one that has just been loaded
		SDL_Log("FZDIAG: before obvconfig.WriteStr(fontName)");
		app.obvconfig.WriteStr("fontName", loadedFontName.c_str());
		SDL_Log("FZDIAG: after obvconfig.WriteStr(fontName)");
	}
	SDL_Log("FZDIAG: font loading returned; name=%s", loadedFontName.empty() ? "(none)" : loadedFontName.c_str());

	// ImVec4 clear_color = ImColor(20, 20, 30);
	ImVec4 clear_color = ImColor(app.m_colors.backgroundColor);
	SDL_Log("FZDIAG: clear color initialized");

	/*
	 * If we've asked to load a file from the command line
	 * then this is where we stage it to be loaded directly
	 * in to OBV
	 */
	if (g.input_file) {
		preload_required = true;
	}

	/*
	 * The sleepout var keeps track of how many iterations of the main loop
	 * are left, without an event having happened before OBV will start to sleep
	 * and continue without redrawing the page.
	 *
	 * The reason we don't just sleep immediately after a non-event is because
	 * sometimes there are internal things that still need to be done on the next
	 * render (such as responding to a mouse click
	 *
	 * For now we've got this set to 3 frames which seems to work okay with OBV.
	 * If you find some things aren't working properly without you having to move
	 * the mouse or 'waking up' OBV then increase to 5 or more.
	 */
	sleepout = 30;
	float angleacc = 0.0;
	bool fzdiag_first_frame = true;
	SDL_Log("FZDIAG: about to enter event/render loop");
	while (!done) {
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first loop iteration entered");

		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			sleepout = 30;
			Renderers::current->processEvent(event);

			if (event.type == SDL_DROPFILE) {
				SDL_Log("FZDIAG: SDL_DROPFILE received: %s", event.drop.file ? event.drop.file : "(null)");
				app.LoadFile(filesystem::u8path(event.drop.file));
				SDL_Log("FZDIAG: SDL_DROPFILE LoadFile returned");
			} else if(event.type == SDL_MULTIGESTURE && event.mgesture.numFingers == 2 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				//Inhibit dragging board area
				app.m_dragging_token = -1;
				//Rotation detected, at least 1°
				if (fabs(event.mgesture.dTheta) > 3.14 / 180.0) {
					angleacc += event.mgesture.dTheta;
					if (angleacc >= 3.14 / 2) {
						// > 90°
						app.Rotate(1);
						angleacc = 0.0;
					} else if (angleacc <= -3.14 / 2) {
						// < 90°
						app.Rotate(-1);
						angleacc = 0.0;
					}
				}
				//Pinch-to-zoom
				else if (fabs(event.mgesture.dDist) > 0.002) {
					int w, h;
					SDL_GetWindowSize(window, &w, &h);
					app.Zoom(event.mgesture.x * w, event.mgesture.y * h, event.mgesture.dDist * app.config.zoomFactor * 10);
				}
			}

			if (event.type == SDL_QUIT) done = true;
		}

		// reset rotation angle accumulator
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			angleacc = 0.0;
		}

		if (app.reloadConfig) {
			app.reloadConfig = false;
			app.obvconfig.Load(configDir + "obv.conf");
			app.ConfigParse();
			clear_color = ImColor(app.m_colors.backgroundColor);
		}

		if (app.reloadFonts) {
			// Needs to happen after frame has been rendered (or before starting a new frame)
			fonts.reload(app.config.fontName);
			app.reloadFonts = false;
		}

		if (!(sleepout--)) {
#ifdef _WIN32
			Sleep(50);
#else
			usleep(50000);
#endif
			sleepout = 0;
			continue;
		} // puts OBV to sleep if nothing is happening.
		// Prepare frame
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame before renderer initFrame");
		Renderers::current->initFrame();
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame after renderer initFrame");
		ImGui::NewFrame();
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame after ImGui::NewFrame");

		// If we have a board to view being passed from command line, then "inject"
		// it here.
		if (preload_required) {
			SDL_Log("FZDIAG: preload LoadFile starting: %s", g.input_file ? g.input_file : "(null)");
			app.LoadFile(filesystem::u8path(g.input_file));
			SDL_Log("FZDIAG: preload LoadFile returned");
			preload_required = false;
		}

		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame before app.Update");
		app.Update();
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame after app.Update");
		if (app.m_wantsQuit) {
			SDL_Event sdlevent;
			sdlevent.type = SDL_QUIT;
			SDL_PushEvent(&sdlevent);
		}

		// Update the title of the SDL app if the board filename has changed. -
		// PLD20160618
		if (app.history_file_has_changed) {
			char scratch[1024];
			snprintf(scratch, sizeof(scratch), "%s - %s", OBV_NAME, app.fhistory.history[0]);
			SDL_SetWindowTitle(window, scratch);
			app.history_file_has_changed = 0;
		}

		// Render frame
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame before ImGui::Render");
		ImGui::Render();
		if (fzdiag_first_frame) SDL_Log("FZDIAG: first frame after ImGui::Render");
		Renderers::current->renderFrame(clear_color);
		if (fzdiag_first_frame) { SDL_Log("FZDIAG: first frame after renderFrame"); fzdiag_first_frame = false; }

		// vsync disabled, manual FPS limiting
		if (!SDL_GL_GetSwapInterval()) {
			static const int FPS = 30;
			static const std::chrono::duration<std::intmax_t, std::ratio<1, FPS>> frameDuration{1};
			static auto nextFrame = std::chrono::steady_clock::now() + frameDuration;

			std::this_thread::sleep_until(nextFrame);
			nextFrame += frameDuration;
		}
	}

	// Cleanup
	Renderers::current->shutdown();

	ImGui::DestroyContext();

	cleanupAndExit(0);
	return 0;
}

// a test that proves the pica200 can read pixels from fcram
// i did this to prove somebody wrong lmfao
#include <citro2d.h>
#include <citro3d.h>
#include <3ds.h>
#include <stdio.h>

#define TEX_SIZE 512
#define TEX_COUNT 10
#define GRID_COLS 5

static const u32 g_colors[TEX_COUNT] = {
	0xFF0000FF, 0xFF00FF00, 0xFFFF0000, 0xFF00FFFF, 0xFFFF00FF,
	0xFFFFFF00, 0xFF0080FF, 0xFFFF0080, 0xFF80FF00, 0xFFFFFFFF,
};

static void texSetup(C3D_Tex* t) {
	C3D_TexSetFilter(t, GPU_NEAREST, GPU_NEAREST);
	C3D_TexSetWrap(t, GPU_REPEAT, GPU_REPEAT);
}

static void makeTexture(int i, C3D_Tex* tex, C2D_Image* img, Tex3DS_SubTexture* sub)
{
	C3D_TexInit(tex, TEX_SIZE, TEX_SIZE, GPU_RGBA8);
	u32* px = (u32*)tex->data;
	size_t n = (size_t)TEX_SIZE * TEX_SIZE;
	u8 r0 = g_colors[i] & 0xFF, g0 = (g_colors[i] >> 8) & 0xFF, b0 = (g_colors[i] >> 16) & 0xFF;
	for (int y = 0; y < TEX_SIZE; y++) {
		float t = (float)y / (float)(TEX_SIZE - 1);
		u32 c = (0xFF << 24) | ((u8)(b0 + (255 - b0) * t) << 16) | ((u8)(g0 + (255 - g0) * t) << 8) | (u8)(r0 + (255 - r0) * t);
		u32* row = px + y * TEX_SIZE;
		for (int x = 0; x < TEX_SIZE; x++) row[x] = c;
	}
	for (int by = 0; by < 4; by++)
		for (int bx = 0; bx < 4; bx++) {
			int bit = by * 4 + bx;
			if (bit >= 10) break;
			u32 bc = (i & (1 << bit)) ? 0xFFFFFFFF : 0xFF000000;
			for (int dy = 0; dy < 4; dy++)
				for (int dx = 0; dx < 4; dx++)
					if (bx * 8 + dx < TEX_SIZE && by * 8 + dy < TEX_SIZE)
						px[(by * 8 + dy) * TEX_SIZE + (bx * 8 + dx)] = bc;
		}
	GSPGPU_FlushDataCache(px, n * 4);
	texSetup(tex);
	*sub = (Tex3DS_SubTexture){ TEX_SIZE, TEX_SIZE, 0, 1, 1, 0 };
	img->tex = tex;
	img->subtex = sub;
}

int main(int argc, char** argv)
{
	gfxInitDefault();
	consoleInit(GFX_BOTTOM, NULL);

	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(256);
	C2D_Prepare();
	C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

	u32 linTotal = linearSpaceFree();
	u32 vramTotal = vramSpaceFree();

	C3D_Tex tex[TEX_COUNT];
	C2D_Image img[TEX_COUNT];
	Tex3DS_SubTexture sub[TEX_COUNT];
	for (int i = 0; i < TEX_COUNT; i++) makeTexture(i, &tex[i], &img[i], &sub[i]);

	C3D_Tex dynTex;
	C2D_Image dynImg;
	Tex3DS_SubTexture dynSub;
	int dynActive = 0;

	printf("\x1b[0;0HA=VRAM(red)  B=FCRAM(purple)  X=unload");

	while (aptMainLoop()) {
		hidScanInput();
		u32 kDown = hidKeysDown();
		if (kDown & KEY_START) break;

		if (kDown & KEY_X && dynActive) {
			if (dynActive == 1) vramFree(dynTex.data);
			else linearFree(dynTex.data);
			dynTex.data = NULL;
			dynActive = 0;
		}
		if (kDown & KEY_A || kDown & KEY_B) {
			if (dynActive) {
				if (dynActive == 1) vramFree(dynTex.data);
				else linearFree(dynTex.data);
				dynTex.data = NULL;
				dynActive = 0;
			}
			int inVram = (kDown & KEY_A) != 0;
			C3D_Tex* t = &dynTex;
			if (inVram) C3D_TexInitVRAM(t, TEX_SIZE, TEX_SIZE, GPU_RGBA8);
			else C3D_TexInit(t, TEX_SIZE, TEX_SIZE, GPU_RGBA8);
			if (t->data) {
				size_t sz = (size_t)TEX_SIZE * TEX_SIZE * 4;
				u32* buf = linearAlloc(sz);
				u32 c = inVram ? 0xFF0000FF : 0xFFFF00FF;
				for (u32 j = 0; j < sz / 4; j++) buf[j] = c;
				GSPGPU_FlushDataCache(buf, sz);
				C3D_TexUpload(t, buf);
				linearFree(buf);
				texSetup(t);
				dynSub = (Tex3DS_SubTexture){ TEX_SIZE, TEX_SIZE, 0, 1, 1, 0 };
				dynImg.tex = t;
				dynImg.subtex = &dynSub;
				dynActive = inVram ? 1 : 2;
			}
		}

		u32 linFree = linearSpaceFree();
		u32 vramFree = vramSpaceFree();

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, C2D_Color32(0x20, 0x20, 0x20, 0xFF));
		C2D_SceneBegin(top);
		for (int i = 0; i < TEX_COUNT; i++)
			C2D_DrawImageAt(img[i], 10 + (i % GRID_COLS) * 78, 10 + (i / GRID_COLS) * 78, 0, NULL, 0.12f, 0.12f);
		if (dynActive) C2D_DrawImageAt(dynImg, 10, 155, 0, NULL, 370.0f / TEX_SIZE, 75.0f / TEX_SIZE);
		C3D_FrameEnd(0);

		printf("\x1b[2;0HIn Use");
		printf("\x1b[3;0HV = %5lu KB  (%3lu MB)", (vramTotal - vramFree) >> 10, (vramTotal - vramFree) >> 20);
		printf("\x1b[4;0HR = %5lu KB  (%3lu MB)", (linTotal - linFree) >> 10, (linTotal - linFree) >> 20);
		printf("\x1b[6;0HFree");
		printf("\x1b[7;0HV = %5lu KB  (%3lu MB)", vramFree >> 10, vramFree >> 20);
		printf("\x1b[8;0HR = %5lu KB  (%3lu MB)", linFree >> 10, linFree >> 20);
		printf("\x1b[9;0H[%s]", dynActive == 1 ? "VRAM" : dynActive == 2 ? "FCRAM" : "none");
	}

	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}

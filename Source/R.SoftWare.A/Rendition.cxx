/*
Copyright (c) 2026 Americus Maximus

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include "Graphics.Basic.hxx"
#include "Renderer.hxx"
#include "RendererValues.hxx"

#include <math.h>

using namespace Renderer;
using namespace RendererModuleValues;

namespace RendererModule
{
    DrawTriangleStructure DrawTriangleParams;

    void CalculateQuadColor(u32 color);
    void DrawHorizontalLineTextureDefault(DrawTriangleStructure* params);

    void DrawTriangleNone(RTLVX* a, RTLVX* b, RTLVX* c) {}

    // 0x60015a70
    void InitializeColorValues(void)
    {
        {
            u16* vs = State.Draw.Colors.Values2;
            for (u32 x = 0; x < 32; x++, vs += 32)
            {
                u16* rvs = vs;
                for (u32 xx = 0, value = 30; xx < 32; xx++, rvs++, value += x)
                {
                    const u16 current = value / 31;
                    *rvs = (31 < current) ? 31 : current;
                }
            }
        }

        {
            u16* vs = State.Draw.Colors.Values1;
            for (u32 x = 0; x < 32; x++, vs += 64)
            {
                u16* rvs = vs;
                for (u32 xx = 0, value = 30; xx < 64; xx++, rvs++, value += x)
                {
                    const u16 current = value / 31;
                    *rvs = (63 < current) ? 63 : current;
                }
            }
        }
    }

    // 0x60015b10
    void InitializeDrawColors(u32 color)
    {
        u32 alpha = (color >> 24) & 0xFF;

        State.Draw.Colors.Red =
            &State.Draw.Colors.Values2[((color >> 16 & 0xFF) * alpha) >> 6 & 0xFFFFFFE0];


        State.Draw.Colors.Green =
            State.DX.Surfaces.Bits == GRAPHICS_BITS_PER_PIXEL_15
            ? &State.Draw.Colors.Values2[((color >> 8 & 0xFF) * alpha) >> 6 & 0xFFFFFFE0]
            : &State.Draw.Colors.Values1[2 * (((color >> 8 & 0xFF) * alpha) >> 6 & 0xFFFFFFE0)];


        State.Draw.Colors.Blue =
            &State.Draw.Colors.Values2[((color & 0xFF) * alpha) >> 6 & 0xFFFFFFE0];
    }

    // 0x60015b90
    void DrawHorizontalLineTextureDefault(DrawTriangleStructure* params)
    {
        u16* start = params->Start;
        u16* end = params->End;

        u32 currentU = params->CurrentU;
        u32 currentV = params->CurrentV;
        const u32 stepU = params->StepU;
        const u32 stepV = params->StepV;

        const u32 modifier = params->Modifier;
        const u16* pixels = params->Pixels;

        for (; start <= end; start++)
        {
            u32 pix = *start;
            u32 tex = pixels[((currentV & modifier) + currentU) >> 15];

            currentU += stepU;
            currentV += stepV;

            u32 red = (pix & RedRendererColorMask)
                + (State.Draw.Colors.Red[(RedRendererColorMask & tex) >> ((u8)RedColorBitsOffset & 0x1F)] << ((u8)RedColorBitsOffset & 0x1F));

            if (RedRendererColorMask < red) { red = RedRendererColorMask; }

            u32 green = (pix & GreenRendererColorMask)
                + (State.Draw.Colors.Green[(GreenRendererColorMask & tex) >> ((u8)GreenColorBitsSize & 0x1F)] << ((u8)GreenColorBitsSize & 0x1F));

            if (GreenRendererColorMask < green) { green = GreenRendererColorMask; }

            u32 blue = (pix & BlueRendererColorMask)
                + State.Draw.Colors.Blue[BlueRendererColorMask & tex];

            if (BlueRendererColorMask < blue) { blue = BlueRendererColorMask; }

            *start = red | green | blue;
        }
    }

    // 0x60015c90
    void DrawQuadColorMask2(RTLVX* a, RTLVX* b, RTLVX* c, RTLVX* d)
    {
        CalculateQuadColor(a->Color);

        /* 1. Order/select reference vertices by Y and X */

        RTLVX* v0 = c;
        RTLVX* vTop = a;
        if (c->XYZ.Y < a->XYZ.Y)
        {
            v0 = a; vTop = c;
            State.Vertexes.Start = a;
        }

        RTLVX* v1 = b;
        if (d->XYZ.Y < b->XYZ.Y)
        {
            v1 = d; d = b;
            State.Vertexes.Start = b;
        }

        RTLVX* vRight = v1;
        RTLVX* vOrigin = vTop;
        if (v1->XYZ.X < vTop->XYZ.X)
        {
            vRight = vTop; vOrigin = v1;
            State.Vertexes.Start = vTop;
        }

        vTop = v0;
        if (d->XYZ.X < v0->XYZ.X)
        {
            vTop = d;
            State.Vertexes.Start = v0;
        }

        /* 2. Compute Y and X spans and 15-bit fixed-point (32768.0) UV step deltas. */

        f32 h = vTop->XYZ.Y - vOrigin->XYZ.Y;
        if (1.0f <= h)
        {
            f32 w = vRight->XYZ.X - vOrigin->XYZ.X;
            if (1.0f <= w)
            {
                s32 uStep = (s32)(((vRight->UV.X - vOrigin->UV.X) / w)
                    * State.Textures.Selected.WidthAsFloat * 32768.0f);
                s32 vStep = (s32)(((vTop->UV.Y - vOrigin->UV.Y) / h)
                    * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                /* 3. Initialize starting fixed-point V coordinate. */
                s32 vFixed = (s32)(vOrigin->UV.Y * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                addr surface = (addr)State.Renderer.Surface.Surface
                    + RendererSurfaceStride * (s32)vOrigin->XYZ.Y + (s32)vOrigin->XYZ.X * sizeof(u16);

                s32 height = (s32)h - 1;
                s32 width = (s32)w - 1;

                /* 4. Outer scanline loop over vertical span. */
                for (s32 y = 0; y < height; y++, vFixed += vStep)
                {
                    u16* pixels = (u16*)surface;
                    s32 uFixed = (s32)(vOrigin->UV.X * State.Textures.Selected.WidthAsFloat * 32768.0f);

                    /* 5. Inner horizontal pixel loop across current scanline. */
                    for (s32 x = 0; x < width; x++, uFixed += uStep, pixels++)
                    {
                        u32 m1 = State.Textures.Selected.ModifierU & uFixed;
                        u32 m2 = State.Textures.Selected.ModifierV & vFixed;

                        // This function is being used with 32-bit textures (format 7).

                        u16 indx = State.Textures.Selected.Pixels[(m1 + m2) >> 15];

                        if (indx != 0)
                        {
                            *pixels = State.Quad.Colors[(indx >> 4) & 0x0F];
                        }
                    }

                    surface += RendererSurfaceStride;
                }
            }
        }
    }

    // 0x60015e90
    void CalculateQuadColor(u32 color)
    {
        const u32 calc = AcquireColorValue(color);

        if (calc != State.Quad.Color)
        {
            State.Quad.Color = calc;

            State.Quad.Colors[0] = 0;
            State.Quad.Colors[1] = (u16)State.Renderer.Colors.Unknown1[8] & (calc >> 1);
            State.Quad.Colors[2] = State.Quad.Colors[1];

            State.Quad.Colors[3] = State.Quad.Colors[1];
            State.Quad.Colors[4] = State.Quad.Colors[1];
            State.Quad.Colors[5] = State.Quad.Colors[1];

            State.Quad.Colors[6] = State.Quad.Colors[1];
            State.Quad.Colors[7] = State.Quad.Colors[1];
            State.Quad.Colors[8] = State.Quad.Colors[1];

            State.Quad.Colors[9] =
                ((u16)State.Renderer.Colors.Unknown3[4] & (calc >> 2)) + State.Quad.Colors[1];
            State.Quad.Colors[10] = State.Quad.Colors[9];
            State.Quad.Colors[11] = State.Quad.Colors[9];

            State.Quad.Colors[12] = calc;
            State.Quad.Colors[13] = calc;
            State.Quad.Colors[14] = calc;
            State.Quad.Colors[15] = calc;
        }
    }

    // 0x60015f50
    void DrawQuadColorMask3(RTLVX* a, RTLVX* b, RTLVX* c, RTLVX* d)
    {
        /* 1. Verify all 4 vertices fall within horizontal viewport bounds [X0, X1]
                and vertical viewport bounds [Y0, Y1] before rasterizing. */

        f32 x0 = (f32)State.ViewPort.X0;
        f32 x1 = (f32)State.ViewPort.X1;
        f32 y0 = (f32)State.ViewPort.Y0;
        f32 y1 = (f32)State.ViewPort.Y1;

        if (x0 <= a->XYZ.X && a->XYZ.X <= x1
            && x0 <= b->XYZ.X && b->XYZ.X <= x1
            && x0 <= c->XYZ.X && c->XYZ.X <= x1
            && x0 <= d->XYZ.X && d->XYZ.X <= x1
            && y0 <= a->XYZ.Y && a->XYZ.Y <= y1
            && y0 <= b->XYZ.Y && b->XYZ.Y <= y1
            && y0 <= c->XYZ.Y && c->XYZ.Y <= y1
            && y0 <= d->XYZ.Y && d->XYZ.Y <= y1)
        {
            /* 2. Order/select reference vertices by Y and X */

            RTLVX* v0 = c;
            RTLVX* vTop = a;
            if (c->XYZ.Y < a->XYZ.Y)
            {
                v0 = a; vTop = c;
                State.Vertexes.Start = a;
            }

            RTLVX* v1 = b;
            if (d->XYZ.Y < b->XYZ.Y) {
                v1 = d; d = b;
                State.Vertexes.Start = b;
            }

            RTLVX* vRight = v1;
            RTLVX* vOrigin = vTop;
            if (v1->XYZ.X < vTop->XYZ.X)
            {
                vRight = vTop; vOrigin = v1;
                State.Vertexes.Start = vTop;
            }

            vTop = v0;
            if (d->XYZ.X < v0->XYZ.X)
            {
                vTop = d;
                State.Vertexes.Start = v0;
            }

            /* 3. Compute Y and X spans and 15-bit fixed-point (32768.0) UV step deltas. */

            f32 h = vTop->XYZ.Y - vOrigin->XYZ.Y;

            if (1.0f <= h)
            {
                f32 w = vRight->XYZ.X - vOrigin->XYZ.X;

                if (1.0f <= w)
                {
                    s32 uStep = (s32)(((vRight->UV.X - vOrigin->UV.X) / w)
                        * State.Textures.Selected.WidthAsFloat * 32768.0f);
                    s32 vStep = (s32)(((vTop->UV.Y - vOrigin->UV.Y) / h)
                        * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                    /* 4. Initialize starting fixed-point V coordinate. */
                    s32 vFixed = (s32)(vOrigin->UV.Y * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                    addr surface = (addr)State.Renderer.Surface.Surface
                        + RendererSurfaceStride * (s32)vOrigin->XYZ.Y + (s32)vOrigin->XYZ.X * sizeof(u16);

                    u32 color = a->Color;

                    s32 height = (s32)h - 1;
                    s32 width = (s32)w - 1;

                    /* 5. Outer scanline loop over vertical span. */
                    for (s32 y = 0; y < height; y++, vFixed += vStep)
                    {
                        u16* pixels = (u16*)surface;
                        s32 uFixed = (s32)(vOrigin->UV.X * State.Textures.Selected.WidthAsFloat * 32768.0f);

                        /* 6. Inner horizontal pixel loop across current scanline. */
                        for (s32 x = 0; x < width; x++, uFixed += uStep, pixels++)
                        {
                            u32 m1 = State.Textures.Selected.ModifierU & uFixed;
                            u32 m2 = State.Textures.Selected.ModifierV & vFixed;

                            // This function is being used with 32-bit textures (format 7).

                            u32 texel = ((u32*)State.Textures.Selected.Pixels)[(m1 + m2) >> 15];

                            u32 indx = texel >> 16;

                            if (indx != 15)
                            {
                                texel = texel & 0x1F;
                                u16 tex =
                                    (((texel * (color >> 16 & 0xFF)) >> 8) << (RedColorBitsOffset & 0x1F))
                                    | (((texel * (color >> 8 & 0xFF)) >> 8) << (GreenColorBitsSize & 0x1F))
                                    | (texel * (color & 0xFF) >> 8);

                                if (indx == 0)
                                {
                                    *pixels = tex;
                                }
                                else
                                {
                                    u16 pix = pixels[0];
                                    *pixels = tex
                                        + (pix >> 1 & (u16)State.Renderer.Colors.Unknown1[indx])
                                        + (pix >> 2 & (u16)State.Renderer.Colors.Unknown3[indx])
                                        + (pix >> 3 & (u16)State.Renderer.Colors.Unknown2[indx])
                                        + (pix >> 4 & (u16)State.Renderer.Colors.Unknown4[indx]);
                                }
                            }
                        }

                        surface += RendererSurfaceStride;
                    }
                }
            }
        }
    }

    // 0x60016330
    void DrawQuadColorMask1(RTLVX* a, RTLVX* b, RTLVX* c, RTLVX* d)
    {
        /* 1. Verify all 4 vertices fall within horizontal viewport bounds [X0, X1]
            and vertical viewport bounds [Y0, Y1] before rasterizing. */

        f32 x0 = (f32)State.ViewPort.X0;
        f32 x1 = (f32)State.ViewPort.X1;
        f32 y0 = (f32)State.ViewPort.Y0;
        f32 y1 = (f32)State.ViewPort.Y1;

        if (x0 <= a->XYZ.X && a->XYZ.X <= x1
            && x0 <= b->XYZ.X && b->XYZ.X <= x1
            && x0 <= c->XYZ.X && c->XYZ.X <= x1
            && x0 <= d->XYZ.X && d->XYZ.X <= x1
            && y0 <= a->XYZ.Y && a->XYZ.Y <= y1
            && y0 <= b->XYZ.Y && b->XYZ.Y <= y1
            && y0 <= c->XYZ.Y && c->XYZ.Y <= y1
            && y0 <= d->XYZ.Y && d->XYZ.Y <= y1)
        {
            /* 2. Order/select reference vertices by Y and X */

            RTLVX* v0 = c;
            RTLVX* vTop = a;
            if (c->XYZ.Y < a->XYZ.Y)
            {
                v0 = a; vTop = c;
                State.Vertexes.Start = a;
            }

            RTLVX* v1 = b;
            if (d->XYZ.Y < b->XYZ.Y) {
                v1 = d; d = b;
                State.Vertexes.Start = b;
            }

            RTLVX* vRight = v1;
            RTLVX* vOrigin = vTop;
            if (v1->XYZ.X < vTop->XYZ.X)
            {
                vRight = vTop; vOrigin = v1;
                State.Vertexes.Start = vTop;
            }

            vTop = v0;
            if (d->XYZ.X < v0->XYZ.X)
            {
                vTop = d;
                State.Vertexes.Start = v0;
            }

            /* 3. Compute Y and X spans and 15-bit fixed-point (32768.0) UV step deltas. */

            f32 h = vTop->XYZ.Y - vOrigin->XYZ.Y;

            if (1.0f <= h)
            {
                f32 w = vRight->XYZ.X - vOrigin->XYZ.X;

                if (1.0f <= w)
                {
                    s32 uStep = (s32)(((vRight->UV.X - vOrigin->UV.X) / w)
                        * State.Textures.Selected.WidthAsFloat * 32768.0f);
                    s32 vStep = (s32)(((vTop->UV.Y - vOrigin->UV.Y) / h)
                        * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                    /* 4. Initialize starting fixed-point V coordinate. */
                    s32 vFixed = (s32)(vOrigin->UV.Y * State.Textures.Selected.WidthSquaredAsFloat * 32768.0f);

                    addr surface = (addr)State.Renderer.Surface.Surface
                        + RendererSurfaceStride * (s32)vOrigin->XYZ.Y + (s32)vOrigin->XYZ.X * sizeof(u16);

                    s32 height = (s32)h - 1;
                    s32 width = (s32)w - 1;

                    /* 5. Outer scanline loop over vertical span. */
                    for (s32 y = 0; y < height; y++, vFixed += vStep)
                    {
                        u16* pixels = (u16*)surface;
                        s32 uFixed = (s32)(vOrigin->UV.X * State.Textures.Selected.WidthAsFloat * 32768.0f);

                        /* 6. Inner horizontal pixel loop across current scanline. */
                        for (s32 x = 0; x < width; x++, uFixed += uStep, pixels++)
                        {
                            u32 m1 = State.Textures.Selected.ModifierU & uFixed;
                            u32 m2 = State.Textures.Selected.ModifierV & vFixed;

                            // This function is being used with 32-bit textures (format 7).

                            u32 texel = ((u32*)State.Textures.Selected.Pixels)[(m1 + m2) >> 15];

                            u32 indx = texel >> 16;

                            if (indx != 15)
                            {
                                if (indx == 0)
                                {
                                    *pixels = (u16)texel;
                                }
                                else
                                {
                                    u16 pix = ((u16*)surface)[0];
                                    *pixels = (u16)texel
                                        + (pix >> 1 & (u16)State.Renderer.Colors.Unknown1[indx])
                                        + (pix >> 2 & (u16)State.Renderer.Colors.Unknown3[indx])
                                        + (pix >> 3 & (u16)State.Renderer.Colors.Unknown2[indx])
                                        + (pix >> 4 & (u16)State.Renderer.Colors.Unknown4[indx]);
                                }
                            }
                        }

                        surface += RendererSurfaceStride;
                    }
                }
            }
        }
    }

    // 0x600166c0
    void DrawQuadViewPortTexture(RTLVX* vertex)
    {
        s32 x0 = (s32)(vertex->XYZ.X);
        s32 y0 = (s32)(vertex->XYZ.Y);

        s32 sx = x0 < State.ViewPort.X0 ? State.ViewPort.X0 : x0;
        s32 sy = y0 < State.ViewPort.Y0 ? State.ViewPort.Y0 : y0;

        s32 tsx = State.Textures.Selected.Width + x0;

        if (State.ViewPort.X1 + 1 < (s32)State.Textures.Selected.Width + x0)
        {
            tsx = State.ViewPort.X1 + 1;
        }

        s32 tsy = State.ViewPort.Y1 + 1;

        if ((s32)State.Textures.Selected.Width + y0 <= State.ViewPort.Y1 + 1)
        {
            tsy = State.Textures.Selected.Width + y0;
        }

        if (sx < (State.ViewPort.X1 + 1) && sy < (State.ViewPort.Y1 + 1)
            && State.ViewPort.X0 <= tsx && State.ViewPort.Y0 <= tsy)
        {
            s32 dx = tsx - sx;
            s32 tlx = (s32)State.Textures.Selected.Width - dx;

            addr texture = (addr)State.Textures.Selected.Pixels
                + (State.Textures.Selected.Width * (sy - y0) + (sx - x0)) * sizeof(u16);
            addr surface = (addr)State.Renderer.Surface.Surface + RendererSurfaceStride * sy + sx * sizeof(u16);

            s32 heigth = tsy - sy;
            s32 width = dx / sizeof(u16);

            for (s32 y = 0; y < heigth; y++, texture += tlx * 2)
            {
                u32* pixels = (u32*)surface;
                u32* texels = (u32*)texture;

                if (dx != 0)
                {
                    for (s32 x = 0; x < width; x++, pixels++, texels++)
                    {
                        u32 tex = texels[0];
                        if (tex != 0x00)
                        {
                            if ((tex & 0xFFFF0000) == 0)
                            {
                                *(u16*)pixels = (u16)tex;
                            }
                            else
                            {
                                if ((tex & 0xFFFF) != 0)
                                {
                                    *pixels = tex;
                                }
                                else
                                {
                                    *(u16*)((addr)pixels + sizeof(u16)) = (u16)(tex >> 16);
                                }
                            }
                        }
                    }

                    texture += dx * 2;
                    surface += dx * 2;
                }

                if ((dx & 1) != 0)
                {
                    if (*(u16*)texture != 0x00)
                    {
                        *(u16*)surface = *(u16*)texture;
                    }

                    surface += 2 * sizeof(u16);
                    texture += 2 * sizeof(u16);
                }

                surface += 4 * ((s32)RendererSurfaceStride / 2 - dx) / 2;
            }
        }
    }

    // 0x60016860
    void DrawQuadVertexColor(RTLVX* a, RTLVX* b, RTLVX* c, RTLVX* d)
    {
        s32 x0 = (s32)a->XYZ.X;
        s32 y0 = (s32)a->XYZ.Y;
        s32 w = (s32)(c->XYZ.X - a->XYZ.X);
        s32 h = (s32)(c->XYZ.Y - a->XYZ.Y);

        if (w >= 0 && h >= 0 && x0 <= State.ViewPort.X1 && y0 <= State.ViewPort.Y1)
        {
            s32 x1 = w + x0;
            s32 y1 = h + y0;

            if (State.ViewPort.X0 <= x1 && State.ViewPort.Y0 <= y1)
            {
                s32 width = w;

                if (x0 < State.ViewPort.X0)
                {
                    x0 = 0;
                    width = x1;
                }

                s32 height = h;

                if (y0 < State.ViewPort.Y0)
                {
                    height = h + y0;
                    y0 = 0;
                }

                if (State.ViewPort.X1 < x0 + width)
                {
                    width = width - ((x0 + width) - State.ViewPort.X1);
                }

                if (State.ViewPort.Y1 < height + y0)
                {
                    height = height - ((height + y0) - State.ViewPort.Y1);
                }

                addr surface = (addr)State.Renderer.Surface.Surface
                    + x0 * sizeof(u16) + RendererSurfaceStride * y0;

                u32 ar = a->Color & 0x00FF0000;
                u32 ag = a->Color & 0x0000FF00;
                u32 ab = a->Color & 0x000000FF;

                u32 agm = ag * 0x100;
                u32 abm = ab * 0x10000;

                u32 br = b->Color & 0x00FF0000;
                u32 bg = b->Color & 0x0000FF00;
                u32 bb = b->Color & 0x000000FF;

                s32 bgm = bg * 0x100;
                u32 bbm = bb * 0x10000;

                u32 cr = c->Color & 0x00FF0000;
                u32 cg = c->Color & 0x0000FF00;
                u32 cb = c->Color & 0x000000FF;

                u32 cgm = cg * 0x100;
                u32 cbm = cb * 0x10000;

                u32 dr = d->Color & 0x00FF0000;
                u32 dg = d->Color & 0x0000FF00;
                u32 db = d->Color & 0x000000FF;

                u32 dgm = dg * 0x100;
                u32 dbm = db * 0x10000;

                s32 delta_ad_red = (d->Color & 0x00FF0000) - ar;
                s32 delta_cb_red = (c->Color & 0x00FF0000) - br;

                for (s32 y = 0; y < height; y++, surface += RendererSurfaceStride)
                {
                    u16* pixels = (u16*)surface;

                    u32 current_red = ar;
                    u32 current_green_modifier = agm;
                    u32 current_blue_modifier = abm;

                    for (s32 x = 0; x < width; x++, pixels++)
                    {
                        u16 red = 0, green = 0;
                        if (State.DX.Surfaces.Bits == GRAPHICS_BITS_PER_PIXEL_16)
                        {
                            red = (u16)((current_red >> 19) << 11);
                            green = (u16)((current_green_modifier >> 19) << 6);
                        }
                        else
                        {
                            red = (u16)((current_red >> 19) << 10);
                            green = (u16)((current_green_modifier >> 19) << 5);
                        }

                        *pixels = red | green | (u16)(current_blue_modifier >> 19);

                        current_red += (s32)(br - ar) / w;
                        current_green_modifier += (s32)(bgm - agm) / w;
                        current_blue_modifier += (s32)(bbm - abm) / w;
                    }

                    ar += delta_ad_red / h;

                    agm += (s32)(dgm - ag * 0x100) / h;
                    abm += (s32)(dbm - ab * 0x10000) / h;

                    br += delta_cb_red / h;

                    bgm += (s32)(cgm - bg * 0x100) / h;
                    bbm += (s32)(cbm - bb * 0x10000) / h;
                }
            }
        }
    }

    // 0x60016b60
    void DrawQuadTextureDiagonal(RTLVX* a, RTLVX* c)
    {
        addr texture = (addr)State.Textures.Selected.Pixels;

        s32 x0 = (s32)(a->XYZ.X);
        s32 y0 = (s32)(a->XYZ.Y);
        s32 w = (s32)(c->XYZ.X) - x0;
        s32 h = (s32)(c->XYZ.Y) - y0;

        if ((w & 1) != 0)
        {
            w = w + 1;
        }

        if ((h & 1) != 0)
        {
            h = h + 1;
        }

        if (w > 0 && h > 0
            && x0 <= State.ViewPort.X1
            && y0 <= State.ViewPort.Y1
            && State.ViewPort.X0 <= (x0 + w)
            && State.ViewPort.Y0 <= (y0 + h))
        {
            s32 uStep = (s32)((State.Textures.Selected.Width * (c->UV.X - a->UV.X) / (f32)w) * 65535.0f);
            s32 vStep = (s32)((State.Textures.Selected.Height * (c->UV.Y - a->UV.Y) / (f32)h) * 65535.0f);

            if (x0 < State.ViewPort.X0)
            {
                w += x0;
                x0 = 0;
            }

            if (y0 < State.ViewPort.Y0)
            {
                h += y0;
                y0 = 0;
            }

            if (State.ViewPort.X1 + 1 < (w + x0))
            {
                w = w - ((w + x0) - State.ViewPort.X1);
            }

            if (State.ViewPort.Y1 + 1 < (h + y0))
            {
                h = h - ((h + y0) - State.ViewPort.Y1);
            }

            s32 modifier = 0;
            addr surface = (addr)State.Renderer.Surface.Surface
                + RendererSurfaceStride * y0 + x0 * sizeof(u16);

            for (s32 y = 0; y < h; y++, surface += RendererSurfaceStride)
            {
                s32 u = 0;
                u16* pixels = (u16*)surface;

                for (s32 x = 0; x < w / 2; x++, pixels += 2)
                {
                    s32 cu = u + uStep;
                    u16 tex = *(u16*)(texture + (u >> 16) * sizeof(u16));

                    u = cu + uStep;
                    u16 pix = *(u16*)(texture + (cu >> 16) * sizeof(u16));

                    if (pix == 0x00)
                    {
                        if (tex != 0x00)
                        {
                            pixels[0] = tex;
                        }
                    }
                    else if (tex == 0x00)
                    {
                        pixels[1] = pix;
                    }
                    else
                    {
                        *(u32*)pixels = (((u32)pix) << 16) | (u32)tex;
                    }
                }

                s32 md = (modifier + vStep) >> 16;
                modifier += vStep - md * 0x10000;

                texture += State.Textures.Selected.Width * md * sizeof(u16);
            }
        }
    }
}

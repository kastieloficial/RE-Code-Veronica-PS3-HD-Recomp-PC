/* Finishing passes of the Direct3D 11 backend, as the Direct3D 12 one does them:
 * anti-aliasing (AA_MODE 1 FXAA, 2 SMAA) with the colour adjustment at the render
 * resolution, then RCAS sharpening at the window's. Included by
 * rsx_d3d11_backend.c only; needs its s_d11 and shader cache. */
#pragma once
#include "AreaTex.h"
#include "SearchTex.h"
#include "smaa_hlsl.h"
#include "rsx_d3d11_post_hlsl.h"

typedef struct DX11PostTex {
    ID3D11Texture2D* tex; ID3D11RenderTargetView* rtv; ID3D11ShaderResourceView* srv; u32 w, h;
} DX11PostTex;
typedef struct DX11PostPass { ID3D11VertexShader* vs; ID3D11PixelShader* ps; int state; } DX11PostPass;

static DX11PostTex  s_post_out, s_post_edges, s_post_weights, s_post_scaled, s_post_area, s_post_search;
static DX11PostPass s_post_fxaa, s_post_adjust, s_post_edge, s_post_weight, s_post_blend, s_post_rcas;
static ID3D11Buffer* s_post_cb;
static ID3D11SamplerState* s_post_samp[2];
static int s_post_active;   /* s_post_out holds this frame, colour adjusted */

static void dx11_post_free(DX11PostTex* t)
{
    if (t->srv) ID3D11ShaderResourceView_Release(t->srv);
    if (t->rtv) ID3D11RenderTargetView_Release(t->rtv);
    if (t->tex) ID3D11Texture2D_Release(t->tex);
    memset(t, 0, sizeof *t);
}

static int dx11_post_tex(DX11PostTex* t, u32 w, u32 h, DXGI_FORMAT fmt, const void* data, u32 pitch)
{
    if (t->tex && t->w == w && t->h == h) return 1;
    dx11_post_free(t);
    D3D11_TEXTURE2D_DESC td = {0};
    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = fmt; td.SampleDesc.Count = 1;
    td.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | (data ? 0u : (UINT)D3D11_BIND_RENDER_TARGET);
    D3D11_SUBRESOURCE_DATA sd = {0}; sd.pSysMem = data; sd.SysMemPitch = pitch;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, data ? &sd : NULL, &t->tex))) { t->tex = NULL; return 0; }
    if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)t->tex, NULL, &t->srv)) ||
        (!data && FAILED(ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)t->tex, NULL, &t->rtv)))) {
        dx11_post_free(t); return 0;
    }
    t->w = w; t->h = h;
    return 1;
}

static ID3DBlob* dx11_post_compile(const char* src, const char* entry, const char* target)
{
    u64 h = 1469598103934665603ull;
    for (const char* p = src; *p; p++) h = (h ^ (u8)*p) * 1099511628211ull;
    for (const char* p = entry; *p; p++) h = (h ^ (u8)*p) * 1099511628211ull;
    ID3DBlob *b = dx11_cache_load("post", h), *e = NULL;
    if (b) return b;
    if (FAILED(D3DCompile(src, strlen(src), "post", NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e))) {
        dx11_log("[D3D11-AA] %s: %s\n", entry, e ? (const char*)ID3D10Blob_GetBufferPointer(e) : "?");
        b = NULL;
    }
    if (e) ID3D10Blob_Release(e);
    dx11_cache_save("post", h, b);
    return b;
}

/* Compiled on first use; a failure is remembered and the caller goes without. */
static int dx11_post_pass(DX11PostPass* p, const char* a, const char* b, const char* c, const char* d, const char* vs, const char* ps)
{
    if (p->state) return p->state > 0;
    p->state = -1;
    const size_t n = strlen(k_d11_aa_common) + strlen(a) + strlen(b) + strlen(c) + strlen(d) + 2u;
    char* src = (char*)malloc(n);
    if (!src) return 0;
    snprintf(src, n, "%s%s%s%s%s", k_d11_aa_common, a, b, c, d);
    ID3DBlob *v = dx11_post_compile(src, vs, "vs_5_0"), *f = dx11_post_compile(src, ps, "ps_5_0");
    free(src);
    if (v && f
        && SUCCEEDED(ID3D11Device_CreateVertexShader(s_d11.device, ID3D10Blob_GetBufferPointer(v), ID3D10Blob_GetBufferSize(v), NULL, &p->vs))
        && SUCCEEDED(ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(f), ID3D10Blob_GetBufferSize(f), NULL, &p->ps)))
        p->state = 1;
    if (v) ID3D10Blob_Release(v);
    if (f) ID3D10Blob_Release(f);
    return p->state > 0;
}

static int dx11_post_init(void)
{
    if (s_post_cb && s_post_samp[1]) return 1;
    D3D11_BUFFER_DESC bd = {0};
    bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (!s_post_cb && FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_post_cb))) { s_post_cb = NULL; return 0; }
    for (int i = 0; i < 2; i++) if (!s_post_samp[i]) {
        D3D11_SAMPLER_DESC sd = {0};
        sd.Filter = i ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxAnisotropy = 1; sd.ComparisonFunc = D3D11_COMPARISON_NEVER; sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(ID3D11Device_CreateSamplerState(s_d11.device, &sd, &s_post_samp[i]))) { s_post_samp[i] = NULL; return 0; }
    }
    return 1;
}

static void dx11_post_draw(const DX11PostPass* p, ID3D11RenderTargetView* rtv, const D3D11_VIEWPORT* vp,
                           const float k[12], ID3D11ShaderResourceView* const srv[5])
{
    static ID3D11ShaderResourceView* const none[5];
    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_post_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        memcpy(map.pData, k, 48);
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_post_cb, 0);
    }
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 5, none);
    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, vp);
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, p->vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, p->ps, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(s_d11.ctx, 0, 1, &s_post_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(s_d11.ctx, 0, 1, &s_post_cb);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 5, srv);
    ID3D11DeviceContext_PSSetSamplers(s_d11.ctx, 0, 2, s_post_samp);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.noblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 5, none);
}

/* The finished scene -> s_post_out, anti-aliased and colour adjusted. Leaves
 * s_post_active 0 when there is nothing to do (or it cannot be done). */
static void dx11_post_scene(int aa, int brightness, int contrast, int saturation)
{
    s_post_active = 0;
    const int adjust = brightness != 0 || contrast != 100 || saturation != 100;
    if ((aa <= 0 && !adjust) || !s_d11.scene_srv || !dx11_post_init()) return;
    const u32 w = s_d11.scene_w, h = s_d11.scene_h;
    if (aa == 2 && !(dx11_post_pass(&s_post_edge,   k_d11_aa_smaa_pre, k_smaa_hlsl, "\n", k_d11_aa_smaa_post, "vs_edge", "ps_edge")
                  && dx11_post_pass(&s_post_weight, k_d11_aa_smaa_pre, k_smaa_hlsl, "\n", k_d11_aa_smaa_post, "vs_weight", "ps_weight")
                  && dx11_post_pass(&s_post_blend,  k_d11_aa_smaa_pre, k_smaa_hlsl, "\n", k_d11_aa_smaa_post, "vs_blend", "ps_blend")
                  && dx11_post_tex(&s_post_area, AREATEX_WIDTH, AREATEX_HEIGHT, DXGI_FORMAT_R8G8_UNORM, areaTexBytes, AREATEX_PITCH)
                  && dx11_post_tex(&s_post_search, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, DXGI_FORMAT_R8_UNORM, searchTexBytes, SEARCHTEX_PITCH)
                  && dx11_post_tex(&s_post_edges, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, NULL, 0)
                  && dx11_post_tex(&s_post_weights, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, NULL, 0))) aa = 0;
    if (aa == 1 && !dx11_post_pass(&s_post_fxaa, k_d11_aa_fxaa, "", "", "", "vs", "ps")) aa = 0;
    if (aa <= 0 && (!adjust || !dx11_post_pass(&s_post_adjust, k_d11_aa_adjust, "", "", "", "vs", "ps"))) return;
    if (!dx11_post_tex(&s_post_out, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, NULL, 0)) return;
    const float k[12] = { 1.0f / (float)w, 1.0f / (float)h, (float)w, (float)h,
                          (float)brightness / 200.0f, (float)contrast / 100.0f, 0.0f, 0.0f,
                          (float)saturation / 100.0f, 0.0f, 0.0f, 0.0f };
    const D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    ID3D11ShaderResourceView* srv[5] = { s_d11.scene_srv, NULL, NULL, NULL, NULL };
    if (aa == 2) {
        static const float zero[4];
        ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, s_post_edges.rtv, zero);
        dx11_post_draw(&s_post_edge, s_post_edges.rtv, &vp, k, srv);
        srv[1] = s_post_edges.srv; srv[2] = s_post_area.srv; srv[3] = s_post_search.srv;
        ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, s_post_weights.rtv, zero);
        dx11_post_draw(&s_post_weight, s_post_weights.rtv, &vp, k, srv);
        srv[4] = s_post_weights.srv;
        dx11_post_draw(&s_post_blend, s_post_out.rtv, &vp, k, srv);
    } else dx11_post_draw(aa == 1 ? &s_post_fxaa : &s_post_adjust, s_post_out.rtv, &vp, k, srv);
    s_post_active = 1;
}

/* RCAS of src (vp's size) into rtv at vp. pct 1..100 as in the launcher. */
static int dx11_post_sharpen(ID3D11ShaderResourceView* src, ID3D11RenderTargetView* rtv, const D3D11_VIEWPORT* vp, int pct)
{
    if (!dx11_post_init() || !dx11_post_pass(&s_post_rcas, k_d11_fsr_hlsl, "", "", "", "vs_fsr", "ps_rcas")) return 0;
    const float k[12] = { 0, 0, 0, 0, 0, 0, vp->TopLeftX, vp->TopLeftY,
                          exp2f(-2.0f * (float)(100 - pct) / 100.0f), vp->Width - 1.0f, vp->Height - 1.0f, 0 };
    ID3D11ShaderResourceView* const srv[5] = { src, NULL, NULL, NULL, NULL };
    dx11_post_draw(&s_post_rcas, rtv, vp, k, srv);
    return 1;
}

static void dx11_post_shutdown(void)
{
    DX11PostTex* t[] = { &s_post_out, &s_post_edges, &s_post_weights, &s_post_scaled, &s_post_area, &s_post_search };
    DX11PostPass* p[] = { &s_post_fxaa, &s_post_adjust, &s_post_edge, &s_post_weight, &s_post_blend, &s_post_rcas };
    for (u32 i = 0; i < 6; i++) {
        dx11_post_free(t[i]);
        if (p[i]->vs) ID3D11VertexShader_Release(p[i]->vs);
        if (p[i]->ps) ID3D11PixelShader_Release(p[i]->ps);
        memset(p[i], 0, sizeof *p[i]);
    }
    for (u32 i = 0; i < 2; i++) if (s_post_samp[i]) { ID3D11SamplerState_Release(s_post_samp[i]); s_post_samp[i] = NULL; }
    if (s_post_cb) { ID3D11Buffer_Release(s_post_cb); s_post_cb = NULL; }
    s_post_active = 0;
}

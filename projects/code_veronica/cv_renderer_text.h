/* Launcher text for the renderer choice (Graphics page, card 03): DirectX 12
 * stays the default; DirectX 11 is an opt-in, lighter path for weak PCs
 * (integrated graphics). One row per launcher language, in Lang order:
 * PT, EN, ES, JA, FR, DE, IT, PL, TR, AR, ZH, KO, RU. */
#pragma once
#include "launcher_i18n.h"

namespace cv_renderer_text {
enum Id { Label, Dx12, Dx11, Note, COUNT };
static const wchar_t* const k_text[LANG_COUNT][COUNT] = {
    /* PT */ {L"Renderizador", L"DirectX 12 (padrão)", L"DirectX 11 (leve, experimental)",
              L"DirectX 11: modo leve e experimental para PCs fracos (vídeo integrado). Se algo aparecer errado, volte para o DirectX 12."},
    /* EN */ {L"Renderer", L"DirectX 12 (default)", L"DirectX 11 (light, experimental)",
              L"DirectX 11: a light, experimental mode for weak PCs (integrated graphics). If anything looks wrong, switch back to DirectX 12."},
    /* ES */ {L"Renderizador", L"DirectX 12 (predeterminado)", L"DirectX 11 (ligero, experimental)",
              L"DirectX 11: modo ligero y experimental para PC modestos (gráficos integrados). Si algo se ve mal, vuelve a DirectX 12."},
    /* JA */ {L"レンダラー", L"DirectX 12（標準）", L"DirectX 11（軽量・実験的）",
              L"DirectX 11：非力なPC（内蔵グラフィックス）向けの軽量な実験的モードです。表示がおかしい場合は DirectX 12 に戻してください。"},
    /* FR */ {L"Moteur de rendu", L"DirectX 12 (par défaut)", L"DirectX 11 (léger, expérimental)",
              L"DirectX 11 : mode léger et expérimental pour les PC modestes (graphismes intégrés). En cas de problème d’affichage, revenez à DirectX 12."},
    /* DE */ {L"Renderer", L"DirectX 12 (Standard)", L"DirectX 11 (leicht, experimentell)",
              L"DirectX 11: leichter, experimenteller Modus für schwache PCs (integrierte Grafik). Sieht etwas falsch aus, zurück zu DirectX 12 wechseln."},
    /* IT */ {L"Renderer", L"DirectX 12 (predefinito)", L"DirectX 11 (leggero, sperimentale)",
              L"DirectX 11: modalità leggera e sperimentale per PC poco potenti (grafica integrata). Se qualcosa appare sbagliato, torna a DirectX 12."},
    /* PL */ {L"Renderer", L"DirectX 12 (domyślny)", L"DirectX 11 (lekki, eksperymentalny)",
              L"DirectX 11: lekki, eksperymentalny tryb dla słabszych PC (zintegrowana grafika). Jeśli coś wygląda źle, wróć do DirectX 12."},
    /* TR */ {L"Oluşturucu", L"DirectX 12 (varsayılan)", L"DirectX 11 (hafif, deneysel)",
              L"DirectX 11: zayıf bilgisayarlar (dahili grafik) için hafif ve deneysel mod. Bir şey yanlış görünürse DirectX 12'ye geri dönün."},
    /* AR */ {L"محرك العرض", L"DirectX 12 (افتراضي)", L"DirectX 11 (خفيف، تجريبي)",
              L"DirectX 11: وضع خفيف وتجريبي للحواسيب الضعيفة (الرسوميات المدمجة). إذا ظهر شيء بشكل خاطئ، فارجع إلى DirectX 12."},
    /* ZH */ {L"渲染器", L"DirectX 12（默认）", L"DirectX 11（轻量，实验性）",
              L"DirectX 11：面向低配电脑（集成显卡）的轻量实验模式。如果画面有问题，请切换回 DirectX 12。"},
    /* KO */ {L"렌더러", L"DirectX 12 (기본)", L"DirectX 11 (경량, 실험적)",
              L"DirectX 11: 저사양 PC(내장 그래픽)를 위한 가벼운 실험적 모드입니다. 화면이 이상하면 DirectX 12로 되돌리세요."},
    /* RU */ {L"Рендерер", L"DirectX 12 (по умолчанию)", L"DirectX 11 (лёгкий, экспериментальный)",
              L"DirectX 11: лёгкий экспериментальный режим для слабых ПК (встроенная графика). Если что-то выглядит неправильно, вернитесь на DirectX 12."},
};
inline const wchar_t* get(int lang, Id id)
{
    if (lang < 0 || lang >= LANG_COUNT) lang = LANG_EN;
    return k_text[lang][id];
}
}

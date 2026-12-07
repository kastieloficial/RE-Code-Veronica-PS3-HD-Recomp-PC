#pragma once
/* The PlayStation face buttons' names, in the launcher's languages (Lang order:
 * pt-BR en es ja fr de it pl tr ar zh ko ru). The other buttons keep their own
 * names (L1, R1, Select, Start, A, B, LB...), as printed on the pads. */
namespace cv_button_names {
enum Id {CROSS,CIRCLE,SQUARE,TRIANGLE,COUNT};
inline constexpr const wchar_t* texts[13][COUNT]={
{L"X",L"Círculo",L"Quadrado",L"Triângulo"},
{L"Cross",L"Circle",L"Square",L"Triangle"},
{L"Equis",L"Círculo",L"Cuadrado",L"Triángulo"},
{L"バツ",L"マル",L"シカク",L"サンカク"},
{L"Croix",L"Rond",L"Carré",L"Triangle"},
{L"Kreuz",L"Kreis",L"Quadrat",L"Dreieck"},
{L"Croce",L"Cerchio",L"Quadrato",L"Triangolo"},
{L"Krzyżyk",L"Kółko",L"Kwadrat",L"Trójkąt"},
{L"Çarpı",L"Daire",L"Kare",L"Üçgen"},
{L"إكس",L"دائرة",L"مربع",L"مثلث"},
{L"叉",L"圆圈",L"方块",L"三角"},
{L"엑스",L"동그라미",L"네모",L"세모"},
{L"Крест",L"Круг",L"Квадрат",L"Треугольник"},
};
constexpr bool complete(){for(const auto& row:texts)for(auto v:row)if(!v||!*v)return false;return true;}
static_assert(complete());
}

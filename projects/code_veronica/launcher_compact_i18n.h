#pragma once
/* Short names and one-line descriptions of the compact rows of the Speedrun
 * Tools page (Ghost and Appearance). Same language order as launcher_i18n.h. */
namespace cv_compact_text {
enum Id {GHOST,GHOST_D,MODE,MODE_D,MODE_RUN,MODE_WAIT,FIGURE,FIGURE_D,TRAIL,TRAIL_D,OPACITY,OPACITY_D,PANEL,PANEL_D,ROWS,ROWS_D,SIZE,SIZE_D,BACK,BACK_D,EDGE,EDGE_D,
         HIDE,HIDE_D,LAST,LAST_D,REC,REC_D,POWER,POWER_D,NOTE,OPEN,RESET,CLEAR,COUNT};
inline constexpr const wchar_t* texts[13][COUNT]={
{L"Fantasma",L"Grava sua rota e mostra o boneco",L"Modo",L"Segue direto ou espera em cada sala",L"Não me espera",L"Me espera",L"Boneco",L"Aparência do fantasma",L"Linha no chão",L"O caminho que ele fez",L"Opacidade",L"Quanto o boneco aparece",
 L"Painel de tempos",L"Tempo da sala, melhor e diferença",L"Salas na lista",L"Quantas aparecem no painel",L"Tamanho",L"Arraste o painel para mudar de lugar",L"Fundo",L"0% deixa transparente",L"Borda",L"A moldura em volta do painel",
 L"Ocultar",L"Some, mas grava",L"Melhor / Última",L"Qual fantasma ver",L"Regravar",L"Depois carregue o save",L"Ligar / Desligar",L"Desligado, não grava",L"Passou na porta, a sala é salva. Bateu o tempo, regrava sozinho.",L"Abrir pasta",L"Resetar posição",L"Limpar gravações"},
{L"Ghost",L"Records your route and shows the figure",L"Mode",L"Keeps going or waits in every room",L"Never waits",L"Waits for me",L"Figure",L"How the ghost looks",L"Floor line",L"The path it took",L"Opacity",L"How visible the figure is",
 L"Timing panel",L"Room time, best and difference",L"Rooms listed",L"How many the panel shows",L"Size",L"Drag the panel to move it",L"Background",L"0% is transparent",L"Border",L"The frame around the panel",
 L"Hide",L"Hidden, still records",L"Best / Last",L"Which ghost to see",L"Re-record",L"Then load the save",L"Turn on / off",L"Off: records nothing",L"Go through a door and the room is saved. Beat the time and it re-records by itself.",L"Open folder",L"Reset position",L"Clear recordings"},
{L"Fantasma",L"Graba tu ruta y muestra la figura",L"Modo",L"Sigue solo o espera en cada sala",L"No me espera",L"Me espera",L"Figura",L"Aspecto del fantasma",L"Línea en el suelo",L"El camino que hizo",L"Opacidad",L"Cuánto se ve la figura",
 L"Panel de tiempos",L"Tiempo, mejor y diferencia",L"Salas en la lista",L"Cuántas muestra el panel",L"Tamaño",L"Arrastra el panel para moverlo",L"Fondo",L"0% es transparente",L"Borde",L"El marco del panel",
 L"Ocultar",L"Oculto, sigue grabando",L"Mejor / Última",L"Qué fantasma ver",L"Regrabar",L"Luego carga la partida",L"Activar / Desactivar",L"Apagado, no graba",L"Al cruzar la puerta, la sala se guarda. Si bates el tiempo, se regraba solo.",L"Abrir carpeta",L"Restablecer posición",L"Borrar grabaciones"},
{L"ゴースト",L"ルートを記録して人形を表示",L"モード",L"先に進むか、部屋ごとに待つか",L"待たない",L"待つ",L"人形",L"ゴーストの見た目",L"床のライン",L"ゴーストが通った道",L"不透明度",L"人形の見えやすさ",
 L"タイムパネル",L"部屋タイム、ベスト、差",L"部屋の数",L"パネルに表示する数",L"サイズ",L"ドラッグで移動できます",L"背景",L"0%で透明",L"枠線",L"パネルの周りの枠",
 L"隠す",L"記録は続く",L"ベスト / 前回",L"表示するゴースト",L"再記録",L"その後セーブをロード",L"オン / オフ",L"オフ中は記録しない",L"ドアを通ると部屋が保存されます。記録更新時は自動で再記録します。",L"フォルダを開く",L"位置をリセット",L"記録を消去"},
{L"Fantôme",L"Enregistre et affiche votre parcours",L"Mode",L"Avance seul ou attend à chaque salle",L"Ne m’attend pas",L"M’attend",L"Silhouette",L"Apparence du fantôme",L"Ligne au sol",L"Le chemin suivi",L"Opacité",L"Visibilité de la silhouette",
 L"Panneau des temps",L"Temps, record et écart",L"Salles listées",L"Nombre dans le panneau",L"Taille",L"Glissez le panneau pour le déplacer",L"Fond",L"0 % : transparent",L"Bordure",L"Le cadre du panneau",
 L"Masquer",L"Enregistre toujours",L"Meilleur / Dernier",L"Fantôme affiché",L"Réenregistrer",L"Puis chargez la partie",L"Activer / Désactiver",L"Éteint : rien n’est gardé",L"Passez une porte : la salle est gardée. Temps battu : réenregistrement automatique.",L"Ouvrir le dossier",L"Réinit. la position",L"Tout effacer"},
{L"Geist",L"Zeichnet deine Route auf und zeigt sie",L"Modus",L"Läuft weiter oder wartet pro Raum",L"Wartet nicht",L"Wartet auf mich",L"Figur",L"Aussehen des Geists",L"Bodenlinie",L"Der gelaufene Weg",L"Deckkraft",L"Sichtbarkeit der Figur",
 L"Zeitenfeld",L"Raumzeit, Bestzeit, Differenz",L"Räume in der Liste",L"Anzahl im Feld",L"Größe",L"Feld mit der Maus verschieben",L"Hintergrund",L"0 % ist durchsichtig",L"Rahmen",L"Der Rand um das Feld",
 L"Ausblenden",L"Zeichnet weiter auf",L"Beste / Letzte",L"Welcher Geist",L"Neu aufnehmen",L"Dann Spielstand laden",L"Ein / Aus",L"Aus: keine Aufnahme",L"Tür passiert: Raum gespeichert. Zeit geschlagen: wird automatisch neu aufgenommen.",L"Ordner öffnen",L"Position zurücksetzen",L"Alles löschen"},
{L"Fantasma",L"Registra il percorso e mostra la figura",L"Modalità",L"Prosegue o aspetta in ogni stanza",L"Non mi aspetta",L"Mi aspetta",L"Figura",L"Aspetto del fantasma",L"Linea a terra",L"Il percorso fatto",L"Opacità",L"Quanto si vede la figura",
 L"Pannello dei tempi",L"Tempo, migliore e differenza",L"Stanze in lista",L"Quante ne mostra il pannello",L"Dimensione",L"Trascina il pannello per spostarlo",L"Sfondo",L"0% è trasparente",L"Bordo",L"La cornice del pannello",
 L"Nascondi",L"Continua a registrare",L"Migliore / Ultimo",L"Quale fantasma vedere",L"Registra di nuovo",L"Poi carica la partita",L"Attiva / Disattiva",L"Spento, non registra",L"Passata la porta, la stanza è salvata. Tempo battuto: si registra di nuovo da solo.",L"Apri cartella",L"Ripristina posizione",L"Cancella tutto"},
{L"Duch",L"Nagrywa trasę i pokazuje postać",L"Tryb",L"Biegnie dalej lub czeka w pokoju",L"Nie czeka",L"Czeka na mnie",L"Postać",L"Wygląd ducha",L"Linia na podłodze",L"Droga, którą przeszedł",L"Krycie",L"Widoczność postaci",
 L"Panel czasów",L"Czas pokoju, najlepszy, różnica",L"Pokoje na liście",L"Ile pokazuje panel",L"Rozmiar",L"Przeciągnij panel, aby przenieść",L"Tło",L"0% to przezroczyste",L"Ramka",L"Obramowanie panelu",
 L"Ukryj",L"Nadal nagrywa",L"Najlepszy / Ostatni",L"Którego ducha widać",L"Nagraj ponownie",L"Potem wczytaj zapis",L"Włącz / Wyłącz",L"Wyłączony nie nagrywa",L"Po przejściu drzwi pokój jest zapisany. Lepszy czas nagra się sam.",L"Otwórz folder",L"Resetuj pozycję",L"Usuń nagrania"},
{L"Hayalet",L"Rotanı kaydeder ve gösterir",L"Mod",L"Devam eder veya her odada bekler",L"Beklemez",L"Beni bekler",L"Figür",L"Hayaletin görünümü",L"Yerdeki çizgi",L"Geçtiği yol",L"Opaklık",L"Figürün görünürlüğü",
 L"Süre paneli",L"Oda süresi, en iyi ve fark",L"Listedeki odalar",L"Panelde kaç oda görünür",L"Boyut",L"Taşımak için paneli sürükle",L"Arka plan",L"%0 saydamdır",L"Kenarlık",L"Panelin çerçevesi",
 L"Gizle",L"Kayda devam eder",L"En iyi / Son",L"Hangi hayalet",L"Yeniden kaydet",L"Sonra kaydı yükle",L"Aç / Kapat",L"Kapalıyken kaydetmez",L"Kapıdan geçince oda kaydedilir. Süreyi geçersen kendisi yeniden kaydeder.",L"Klasörü aç",L"Konumu sıfırla",L"Kayıtları sil"},
{L"الشبح",L"يسجل مسارك ويعرض المجسم",L"الوضع",L"يتابع أو ينتظر في كل غرفة",L"لا ينتظرني",L"ينتظرني",L"المجسم",L"مظهر الشبح",L"خط الأرض",L"الطريق الذي سلكه",L"الشفافية",L"مدى ظهور المجسم",
 L"لوحة الأوقات",L"وقت الغرفة والأفضل والفرق",L"الغرف في القائمة",L"عدد الغرف في اللوحة",L"الحجم",L"اسحب اللوحة لنقلها",L"الخلفية",L"0% شفافة",L"الإطار",L"الإطار حول اللوحة",
 L"إخفاء",L"يستمر التسجيل",L"الأفضل / الأخير",L"أي شبح يظهر",L"إعادة التسجيل",L"ثم حمّل الحفظ",L"تشغيل / إيقاف",L"عند الإيقاف لا يسجل",L"عند عبور الباب تُحفظ الغرفة. وإذا كسرت الوقت يُعاد التسجيل تلقائيًا.",L"فتح المجلد",L"إعادة الموضع",L"مسح التسجيلات"},
{L"幽灵",L"记录路线并显示人形",L"模式",L"一直前进或在每个房间等待",L"不等我",L"等我",L"人形",L"幽灵的外观",L"地面线条",L"它走过的路线",L"不透明度",L"人形的可见程度",
 L"计时面板",L"房间时间、最佳和差值",L"列出的房间",L"面板显示的数量",L"大小",L"拖动面板可移动位置",L"背景",L"0% 为透明",L"边框",L"面板四周的边框",
 L"隐藏",L"仍会继续记录",L"最佳 / 上次",L"显示哪个幽灵",L"重新记录",L"然后读取存档",L"开启 / 关闭",L"关闭时不记录",L"通过门后房间会保存。打破时间会自动重新记录。",L"打开文件夹",L"重置位置",L"清除记录"},
{L"고스트",L"경로를 기록하고 모습을 표시",L"모드",L"계속 가거나 방마다 기다림",L"기다리지 않음",L"나를 기다림",L"모습",L"고스트의 외형",L"바닥 선",L"지나간 길",L"불투명도",L"모습이 보이는 정도",
 L"시간 패널",L"방 시간, 최고 기록, 차이",L"표시할 방",L"패널에 보이는 개수",L"크기",L"패널을 끌어 옮기세요",L"배경",L"0%는 투명",L"테두리",L"패널 둘레의 틀",
 L"숨기기",L"기록은 계속됨",L"최고 / 마지막",L"표시할 고스트",L"다시 기록",L"그다음 저장을 불러오기",L"켜기 / 끄기",L"끄면 기록 안 함",L"문을 지나면 방이 저장됩니다. 기록을 깨면 자동으로 다시 기록합니다.",L"폴더 열기",L"위치 초기화",L"기록 지우기"},
{L"Призрак",L"Записывает маршрут и показывает фигуру",L"Режим",L"Идёт дальше или ждёт в комнате",L"Не ждёт",L"Ждёт меня",L"Фигура",L"Вид призрака",L"Линия на полу",L"Пройденный путь",L"Непрозрачность",L"Видимость фигуры",
 L"Панель времени",L"Время, лучшее и разница",L"Комнат в списке",L"Сколько видно на панели",L"Размер",L"Перетащите панель мышью",L"Фон",L"0% — прозрачный",L"Рамка",L"Контур вокруг панели",
 L"Скрыть",L"Запись продолжается",L"Лучший / Последний",L"Какой призрак виден",L"Перезаписать",L"Затем загрузите игру",L"Вкл. / Выкл.",L"Выключен — не пишет",L"Прошли дверь — комната сохранена. Побили время — перезапишется само.",L"Открыть папку",L"Сбросить позицию",L"Удалить записи"},
};
constexpr bool complete(){for(const auto& row:texts)for(auto t:row)if(!t||!*t)return false;return true;}
static_assert(complete());
}

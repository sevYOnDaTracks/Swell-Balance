#include "FactoryPresets.h"
#include "../SwellLang.h"
#include <cmath>

namespace swell::presets
{
float attackFromMs (double ms)  { return (float) juce::jlimit (0.0, 10.0, 10.0 * std::log (ms / 5.0) / std::log (60.0)); }
float releaseFromMs (double ms) { return (float) juce::jlimit (0.0, 10.0, 10.0 * std::log (ms / 30.0) / std::log (100.0)); }

namespace
{
// Fluent builder over plain parameter values. Region index: 0 Lows, 1 Low Mids, 2 High Mids, 3 Highs.
struct V
{
    std::vector<std::pair<juce::String, float>> v;
    static const char* key (int r) { static const char* k[] { "lows", "lowMids", "highMids", "highs" }; return k[r]; }

    V& amount (float x)          { v.push_back ({ "amount", x }); return *this; }
    V& attackMs (double ms)      { v.push_back ({ "attack", attackFromMs (ms) }); return *this; }
    V& releaseMs (double ms)     { v.push_back ({ "release", releaseFromMs (ms) }); return *this; }
    V& squash (float x, float cal = 0.0f) { v.push_back ({ "squash", x }); if (cal != 0.0f) v.push_back ({ "squashCal", cal }); return *this; }
    V& region (int r, float hz, float pref) { v.push_back ({ juce::String (key (r)) + "Freq", hz }); v.push_back ({ juce::String (key (r)) + "Pref", pref }); return *this; }
    V& off (int r)               { v.push_back ({ juce::String (key (r)) + "On", 0.0f }); return *this; }
    V& range (float lo, float hi) { v.push_back ({ "rangeLo", lo }); v.push_back ({ "rangeHi", hi }); return *this; }
    V& mix (float pct)           { v.push_back ({ "mix", pct }); return *this; }
    V& independent()             { v.push_back ({ "stereoMode", 1.0f }); return *this; }
    V& quality (int q)           { v.push_back ({ "quality", (float) q }); return *this; }
    V& trim (float db)           { v.push_back ({ "wetTrim", db }); return *this; }   // equal-loudness bypass A/B
    operator std::vector<std::pair<juce::String, float>>() const { return v; }
};

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

std::vector<FactoryPreset> makeBank()
{
    std::vector<FactoryPreset> b;
    // name, category and keywords are stable English keys (state, host program names, search);
    // description and listening note are displayed, in the interface language
    auto add = [&b] (const char* name, const char* cat, const char* kw, juce::String desc, juce::String listen, const V& v)
    { b.push_back ({ u8 (name), u8 (cat), u8 (kw), std::move (desc), std::move (listen), v }); };

    // Each entry: what the listener should hear (comment), then the values chosen for it.
    // Measured figures come from the offline renders (equal-loudness band deltas, see docs/DESIGN.md).

    //======================================================================== Vocals (8)
    // Hear: words step forward in 2-5 kHz on a dark lead, vowels keep their weight, S/T no harder.
    add ("SM7B · Open Lead", "Vocals",
         "SM7B Shure dynamic lead rap pop rnb words lyrics intelligibility diction presence clarity dark muffled buried beat",
         swell::tr ("If the words of an SM7B lead get lost behind the beat while the low end is already right, load this preset, then raise High Mids until every word can be followed at low volume.",
                    "Si les paroles d'un lead au SM7B se perdent derrière le beat alors que le grave est déjà en place, charge ce preset puis monte High Mids jusqu'à ce que chaque mot se suive à bas volume.",
                    "Si la letra de una voz principal grabada con SM7B se pierde detrás del beat aunque los graves ya están bien, carga este preset y sube High Mids hasta que cada palabra se entienda a bajo volumen."),
         swell::tr ("Consonants and word onsets stand out in the upper mids (2-5 kHz); the weight of the vowels and the low end stay the same; S and T sounds get no sharper.",
                    "Les consonnes et le début des mots ressortent dans le médium-aigu (2-5 kHz) ; le poids des voyelles et le bas restent identiques ; les S et T ne piquent pas davantage.",
                    "Las consonantes y el inicio de las palabras destacan en los medios agudos (2-5 kHz); el peso de las vocales y los graves no cambian; las S y las T no pican más."),
         V().amount (6.5f).attackMs (20).releaseMs (150).squash (2.5f, 1.0f)
            .off (0).region (1, 420.0f, 1.5f).region (2, 3000.0f, 5.5f).region (3, 10000.0f, 1.5f)
            .range (90.0f, 18000.0f));

    // Hear: the low bump on loaded syllables flattens (about 3 dB), light passages keep their body, highs untouched.
    add ("SM7B · Close Mic Control", "Vocals",
         "SM7B Shure dynamic close mic proximity effect boomy vowels low end swelling syllables steady body lows low mids",
         swell::tr ("If the low end swells on stressed syllables when the singer is right on the SM7B, load this preset, then raise Squash until the low end settles.",
                    "Si le bas gonfle sur les syllabes appuyées quand la voix colle au SM7B, charge ce preset puis monte Squash jusqu'à ce que le grave se stabilise.",
                    "Si los graves se hinchan en las sílabas marcadas cuando la voz está pegada al SM7B, carga este preset y sube Squash hasta que los graves se estabilicen."),
         swell::tr ("Heavy syllables lose their low bump (120-400 Hz) while lighter passages keep their body; the highs are untouched and the take doesn't get thinner.",
                    "Les syllabes chargées perdent leur bosse dans le bas (120-400 Hz) pendant que les passages légers gardent leur corps ; l'aigu n'est pas touché et la prise ne s'amincit pas.",
                    "Las sílabas cargadas pierden su bulto en los graves (120-400 Hz) mientras los pasajes suaves conservan su cuerpo; los agudos no se tocan y la toma no adelgaza."),
         V().amount (8.0f).attackMs (20).releaseMs (300).squash (8.0f, -1.0f)
            .region (0, 180.0f, 2.0f).region (1, 350.0f, 1.0f).off (2).off (3)
            .range (70.0f, 20000.0f));

    // Hear: the flow sits in front of a dense beat, presence follows every syllable, lows leave room for the 808.
    add ("Rap Lead · Dense Beat", "Vocals",
         "rap lead vocal dense busy beat cut through words fast flow drill trap",
         swell::tr ("If a rap lead disappears into a busy beat, load this preset, then raise Amount until the flow comes forward without getting harsh.",
                    "Si un lead rap disparaît dans un beat chargé, charge ce preset puis monte Amount jusqu'à ce que le flow passe devant sans durcir.",
                    "Si una voz de rap desaparece en un beat cargado, carga este preset y sube Amount hasta que el flow pase delante sin endurecerse."),
         swell::tr ("Every syllable stays equally clear in a full beat: presence follows the flow, and the low end leaves room for the 808 and kicks.",
                    "Chaque syllabe garde la même netteté dans un beat plein : la présence suit le débit, le bas laisse de la place à la 808 et aux kicks.",
                    "Cada sílaba mantiene la misma nitidez en un beat lleno: la presencia sigue al flow y los graves dejan sitio al 808 y a los bombos."),
         V().amount (7.0f).attackMs (14).releaseMs (100).squash (3.0f)
            .region (0, 120.0f, -2.0f).region (1, 450.0f, -1.0f).region (2, 2800.0f, 4.0f).region (3, 9000.0f, 1.0f)
            .range (70.0f, 18000.0f));

    // Hear: loud phrases lose a little low-mid weight, breaths and quiet tails are left at their level.
    add ("R&B Intimate · Keep Breath", "Vocals",
         "rnb r&b intimate soft vocal breath breathy airy close smooth whisper",
         swell::tr ("If an intimate R&B vocal must stay soft and keep its breath, load this preset, then set Highs to dial in the air.",
                    "Si une voix R&B intime doit rester douce et garder son souffle, charge ce preset puis règle Highs pour doser l'air.",
                    "Si una voz R&B íntima debe seguir suave y conservar su aliento, carga este preset y ajusta Highs para dosificar el aire."),
         swell::tr ("The vocal stays close and smooth: only loud phrases are held back slightly, while breaths and phrase endings keep their level.",
                    "La voix reste proche et lisse : seules les phrases fortes sont légèrement retenues, les respirations et les fins de phrase gardent leur niveau.",
                    "La voz sigue cercana y lisa: solo las frases fuertes se contienen un poco; las respiraciones y los finales de frase mantienen su nivel."),
         V().amount (3.0f).attackMs (150).releaseMs (1500)
            .region (0, 110.0f, 0.0f).region (1, 400.0f, -1.0f).region (2, 2500.0f, -0.5f).region (3, 11000.0f, 2.0f)
            .range (70.0f, 20000.0f));

    // Hear: the 3-5 kHz bite rounds off by 2-3 dB, a little more on loud notes; nothing below 1 kHz moves.
    add ("Chorus Edge Tamer", "Vocals",
         "sung vocal chorus harsh hard high mids belting shouty edge singer",
         swell::tr ("If a sung vocal turns harsh in the choruses, load this preset, then raise Squash until the loud notes round off.",
                    "Si une voix chantée devient dure dans les refrains, charge ce preset puis monte Squash jusqu'à ce que les notes fortes s'arrondissent.",
                    "Si una voz cantada se vuelve dura en los estribillos, carga este preset y sube Squash hasta que las notas fuertes se redondeen."),
         swell::tr ("The 3-5 kHz bite rounds off by 2 to 3 dB, a little more on loud notes; the verses are softened slightly too, while the lows and body don't move.",
                    "La morsure 3-5 kHz s'arrondit de 2 à 3 dB, un peu plus sur les notes fortes ; les couplets sont aussi légèrement adoucis, le bas et le corps ne bougent pas.",
                    "La mordida de 3-5 kHz se redondea de 2 a 3 dB, algo más en las notas fuertes; las estrofas también se suavizan un poco y los graves y el cuerpo no se mueven."),
         V().amount (6.0f).attackMs (30).releaseMs (300).squash (3.0f, 1.0f)
            .off (0).off (1).region (2, 3500.0f, 3.0f).off (3));

    // Hear: doubles get a little darker and about 1.5 dB quieter, so they sit behind the lead; width unchanged.
    // Measured in the beat: at equal loudness the lead/doubles ratio barely moves, the tuck comes from the level drop.
    add ("Doubles · Make Room", "Vocals",
         "doubles double tracks backing stereo masking lead behind tuck blend",
         swell::tr ("If the doubles mask the lead, load this preset on their bus, then lower High Mids until the lead comes back in front.",
                    "Si les doublures masquent le lead, charge ce preset sur leur bus puis baisse High Mids jusqu'à ce que le lead repasse devant.",
                    "Si los dobles tapan la voz principal, carga este preset en su bus y baja High Mids hasta que la voz principal vuelva a estar delante."),
         swell::tr ("The doubles lose a little top end and about 1.5 dB, and sit behind the lead; their stereo width stays the same. The effect mostly comes from that drop: if the lead is still masked, pull down the doubles' fader too.",
                    "Les doublures perdent un peu d'aigu et environ 1,5 dB, et passent derrière le lead ; leur largeur stéréo reste la même. L'effet vient surtout de ce recul : si le lead reste masqué, baisse aussi le fader des doublures.",
                    "Los dobles pierden algo de agudos y unos 1,5 dB, y pasan detrás de la voz principal; su anchura estéreo no cambia. El efecto viene sobre todo de ese retroceso: si la voz principal sigue tapada, baja también el fader de los dobles."),
         V().amount (8.0f).attackMs (39).releaseMs (300).squash (2.0f)
            .region (0, 150.0f, -2.0f).region (1, 500.0f, -1.5f).region (2, 3000.0f, -10.0f).region (3, 9000.0f, -4.0f)
            .range (90.0f, 20000.0f).independent());

    // Hear: the 150-700 Hz build-up of the stack drops 1-2 dB, the stack stays wide and the top a bit clearer.
    add ("Stacked Harmonies · Thin Out", "Vocals",
         "harmonies stacks stacked choir backing thick muddy low mids build up",
         swell::tr ("If a harmony stack gets thick when all the voices come in, load this preset, then lower Low Mids until the stack breathes.",
                    "Si un empilement d'harmonies s'épaissit quand toutes les voix entrent, charge ce preset puis baisse Low Mids jusqu'à ce que l'empilement respire.",
                    "Si un apilado de armonías se espesa cuando entran todas las voces, carga este preset y baja Low Mids hasta que el apilado respire."),
         swell::tr ("The stack stays wide and full, but the low mids no longer clump together as the voices add up.",
                    "L'empilement reste large et plein, mais le bas-médium ne s'agglutine plus quand les voix s'additionnent.",
                    "El apilado sigue ancho y lleno, pero los medios graves ya no se amontonan cuando se suman las voces."),
         V().amount (6.0f).attackMs (60).releaseMs (700).squash (4.0f)
            .region (0, 140.0f, -2.0f).region (1, 350.0f, -3.0f).region (2, 2500.0f, 0.0f).region (3, 10000.0f, 1.0f)
            .range (80.0f, 20000.0f).trim (1.0f));

    // Hear: phrases recorded off-axis get their top back, the tone gap between phrases is halved.
    add ("Spoken · Steady Tone", "Vocals",
         "spoken voice podcast voiceover narration timbre changes distance off axis consistent",
         swell::tr ("If the tone of a spoken voice changes from one sentence to the next, load this preset, then raise Amount until the sentences sound alike.",
                    "Si le timbre d'une voix parlée change d'une phrase à l'autre, charge ce preset puis monte Amount jusqu'à ce que les phrases sonnent pareil.",
                    "Si el timbre de una voz hablada cambia de una frase a otra, carga este preset y sube Amount hasta que las frases suenen igual."),
         swell::tr ("From one sentence to the next, the difference in tone shrinks clearly, as if the speaker had stayed closer to the mic.",
                    "D'une phrase à l'autre, l'écart de timbre se réduit nettement, comme si la personne s'était moins éloignée du micro.",
                    "De una frase a otra, la diferencia de timbre se reduce claramente, como si la persona se hubiera alejado menos del micro."),
         V().amount (7.0f).attackMs (150).releaseMs (1200)
            .region (0, 120.0f, 0.0f).region (1, 500.0f, 0.0f).region (2, 2500.0f, 1.0f).region (3, 8000.0f, 0.0f)
            .range (70.0f, 16000.0f));

    //======================================================================== Bass & 808 (4)
    // Hear: the note that jumps out comes down toward the others (note-to-note spread about a third smaller).
    add ("808 · Even Notes", "Bass & 808",
         "808 bass sub notes uneven dominant note jumps out boom trap drill",
         swell::tr ("If some 808 notes jump out louder than the others, load this preset, then raise Squash until all the notes carry the same weight.",
                    "Si certaines notes de la 808 ressortent plus fort que les autres, charge ce preset puis monte Squash jusqu'à ce que toutes les notes pèsent pareil.",
                    "Si algunas notas del 808 destacan más que las otras, carga este preset y sube Squash hasta que todas las notas pesen lo mismo."),
         swell::tr ("The note that jumped out comes back down toward the others and no longer covers the rest of the line; the sub keeps its depth.",
                    "La note qui sautait au visage redescend vers les autres et ne couvre plus le reste de la ligne ; le sub garde sa profondeur.",
                    "La nota que saltaba a la cara baja hacia las demás y ya no tapa el resto de la línea; el sub conserva su profundidad."),
         V().amount (1.0f).attackMs (20).releaseMs (300).squash (6.0f)
            .region (0, 60.0f, 0.0f).region (1, 300.0f, 0.0f).off (2).off (3)
            .range (25.0f, 2000.0f).trim (2.0f));

    // Hear: existing 808 harmonics (350 Hz-3 kHz) rise about 2 dB so notes read on phones; a pure sine barely changes.
    add ("808 · Small Speaker Lift", "Bass & 808",
         "808 bass harmonics small speakers phone laptop earbuds translation audible",
         swell::tr ("If the 808 disappears on phones even though it already has harmonics, load this preset, then raise Low Mids; it creates no harmonics, so a pure sine must be saturated first.",
                    "Si la 808 disparaît sur téléphone alors qu'elle a déjà des harmoniques, charge ce preset puis monte Low Mids ; il ne crée aucune harmonique, une sinusoïde pure doit d'abord être saturée.",
                    "Si el 808 desaparece en el móvil aunque ya tiene armónicos, carga este preset y sube Low Mids; no crea armónicos, así que una senoidal pura debe saturarse primero."),
         swell::tr ("On small speakers the notes become easier to follow, because their existing harmonics rise by about 2 dB; the sub doesn't move.",
                    "Sur petits haut-parleurs, les notes deviennent plus lisibles car leurs harmoniques déjà présentes montent d'environ 2 dB ; le sub ne bouge pas.",
                    "En altavoces pequeños las notas se distinguen mejor, porque sus armónicos ya presentes suben unos 2 dB; el sub no se mueve."),
         V().amount (7.0f).attackMs (30).releaseMs (300)
            .region (0, 60.0f, 3.0f).region (1, 400.0f, 7.0f).region (2, 1200.0f, 4.0f).off (3)
            .range (30.0f, 5000.0f));

    // Hear: loud and soft notes of a DI line get closer (note level spread about 20 % smaller).
    add ("DI Bass · Even Out", "Bass & 808",
         "bass DI direct electric bass uneven notes strings fingers inconsistent",
         swell::tr ("If a DI bass varies from one note or string to the next, load this preset, then raise Squash until the line is even.",
                    "Si une basse DI varie d'une note ou d'une corde à l'autre, charge ce preset puis monte Squash jusqu'à ce que la ligne soit régulière.",
                    "Si un bajo por DI varía de una nota o una cuerda a otra, carga este preset y sube Squash hasta que la línea quede pareja."),
         swell::tr ("Notes that are too loud move closer to the others and the line feels more even, without changing the tone of the bass.",
                    "Les notes trop fortes se rapprochent des autres et la ligne paraît plus régulière, sans changer le timbre de la basse.",
                    "Las notas demasiado fuertes se acercan a las demás y la línea suena más pareja, sin cambiar el timbre del bajo."),
         V().amount (2.0f).attackMs (8).releaseMs (150).squash (10.0f, -3.0f)
            .region (0, 80.0f, 0.0f).region (1, 400.0f, 0.0f).region (2, 1500.0f, 0.0f).off (3)
            .range (30.0f, 5000.0f));

    // Hear: only the 180-700 Hz part of the bass drops about 1.5 dB; sub and weight stay put.
    add ("Bass · Clear the Vocal", "Bass & 808",
         "bass round warm masking vocal low mids chest room for voice",
         swell::tr ("If a round bass masks the low end of the vocal, load this preset on the bass, then lower Low Mids until the body of the vocal comes back.",
                    "Si une basse ronde masque le bas de la voix, charge ce preset sur la basse puis baisse Low Mids jusqu'à ce que le corps de la voix revienne.",
                    "Si un bajo redondo tapa la parte grave de la voz, carga este preset en el bajo y baja Low Mids hasta que vuelva el cuerpo de la voz."),
         swell::tr ("The bass keeps its sub and weight, but the 200-700 Hz zone clears and the chest of the vocal reappears.",
                    "La basse garde son sub et son poids, mais la zone 200-700 Hz se libère et la poitrine de la voix réapparaît.",
                    "El bajo conserva su sub y su peso, pero la zona de 200-700 Hz se libera y reaparece el pecho de la voz."),
         V().amount (7.0f).attackMs (39).releaseMs (300).squash (2.0f)
            .off (0).region (1, 300.0f, -8.0f).off (2).off (3)
            .range (25.0f, 5000.0f));

    //======================================================================== Drums (4)
    // Hear: the first hit is untouched, the ringing low tail is about 1 dB shorter/lower.
    add ("Kick · Short Boom", "Drums",
         "kick drum resonance ringing boom tail long decay tight",
         swell::tr ("If the kick's resonance hangs on after the hit, load this preset, then raise Amount until the boom tightens.",
                    "Si la résonance du kick traîne après l'impact, charge ce preset puis monte Amount jusqu'à ce que le boom se resserre.",
                    "Si la resonancia del bombo se arrastra después del golpe, carga este preset y sube Amount hasta que el boom se ajuste."),
         swell::tr ("The initial hit stays intact; the lingering low resonance drops slightly and the kick feels a little shorter. A subtle effect: listen to the tail, not the attack.",
                    "Le premier impact reste entier ; la résonance grave qui traîne descend légèrement et le kick paraît un peu plus court. Effet discret : écoute la queue, pas l'attaque.",
                    "El primer golpe queda intacto; la resonancia grave que se arrastra baja ligeramente y el bombo parece algo más corto. Efecto discreto: escucha la cola, no el ataque."),
         V().amount (8.0f).attackMs (120).releaseMs (120)
            .region (0, 60.0f, -3.0f).off (1).off (2).off (3)
            .range (25.0f, 16000.0f).quality (0));

    // Hear: the 150-700 Hz body of a thin snare rises about 2 dB, the crack stays the same.
    add ("Snare · Fill the Body", "Drums",
         "snare thin body weak fat fill crack",
         swell::tr ("If the snare lacks body, load this preset, then raise Low Mids until it thickens without losing its crack.",
                    "Si la caisse claire manque de corps, charge ce preset puis monte Low Mids jusqu'à ce qu'elle s'épaississe sans perdre son claquant.",
                    "Si a la caja le falta cuerpo, carga este preset y sube Low Mids hasta que engorde sin perder su chasquido."),
         swell::tr ("The snare thickens around 200 Hz and its crack stays the same; only the fundamental already there comes up.",
                    "La caisse claire s'épaissit autour de 200 Hz, son claquant reste le même ; seule la fondamentale déjà présente monte.",
                    "La caja engorda alrededor de 200 Hz y su chasquido no cambia; solo sube la fundamental que ya estaba presente."),
         V().amount (7.0f).attackMs (20).releaseMs (230).squash (2.0f)
            .region (0, 90.0f, -2.0f).region (1, 220.0f, 8.0f).region (2, 3500.0f, -1.0f).region (3, 9000.0f, 0.0f));

    // Hear: accented hats come down about 3 dB, soft hits stay at their level, so the groove evens out.
    add ("Hats · Soft Accents", "Drums",
         "hi hat hihat hats cymbal harsh accents sharp piercing",
         swell::tr ("If the hi-hat accents sting, load this preset, then raise Squash until the loud hits no longer poke out.",
                    "Si les accents de charleston piquent, charge ce preset puis monte Squash jusqu'à ce que les coups forts ne dépassent plus.",
                    "Si los acentos del charles pican, carga este preset y sube Squash hasta que los golpes fuertes dejen de sobresalir."),
         swell::tr ("Accented hits lose their sting, while the soft hits and the groove stay the same.",
                    "Les coups accentués perdent leur piqûre, les coups légers et le groove restent identiques.",
                    "Los golpes acentuados pierden su picor; los golpes suaves y el groove no cambian."),
         V().amount (4.0f).attackMs (5).releaseMs (80).squash (10.0f, -4.0f)
            .off (0).off (1).region (2, 5000.0f, 0.0f).region (3, 10000.0f, 0.0f)
            .range (2000.0f, 20000.0f).quality (0));

    // Hear: the boom between hits tightens (body about 1.5 dB lower), attacks keep their level.
    add ("Drum Bus · Tight Lows", "Drums",
         "drum bus drums group boom boomy body tight lows sustain room",
         swell::tr ("If the drum bus drags and swells in the low end between hits, load this preset, then set Mix to dial in how much it tightens.",
                    "Si le bus batterie traîne et gonfle dans le bas entre les coups, charge ce preset puis règle Mix pour doser le resserrement.",
                    "Si el bus de batería se arrastra y se hincha en los graves entre golpes, carga este preset y ajusta Mix para dosificar cuánto se ajusta."),
         swell::tr ("The low body after each hit tightens; the attack keeps its level. This preset adds no punch, it removes swelling.",
                    "Le corps grave qui suit chaque coup se resserre ; l'attaque garde son niveau. Ce preset n'ajoute pas de punch, il retire du gonflement.",
                    "El cuerpo grave que sigue a cada golpe se ajusta; el ataque mantiene su nivel. Este preset no añade pegada, quita hinchazón."),
         V().amount (3.0f).attackMs (60).releaseMs (230).squash (4.0f, -1.0f).mix (70.0f));

    //======================================================================== Guitar & Keys (3)
    // Hear: bright strums lose 2-4 dB above 2 kHz on loud passages; the low body is unchanged.
    add ("Acoustic · Smooth Strums", "Guitar & Keys",
         "acoustic guitar pick strum strumming bright harsh brittle top end",
         swell::tr ("If an acoustic guitar gets bright and brittle on hard strums, load this preset, then raise Squash until the top end softens.",
                    "Si une guitare acoustique devient brillante et cassante sur les grattés forts, charge ce preset puis monte Squash jusqu'à ce que l'aigu s'adoucisse.",
                    "Si una guitarra acústica se vuelve brillante y quebradiza en los rasgueos fuertes, carga este preset y sube Squash hasta que los agudos se suavicen."),
         swell::tr ("Above 2 kHz, hard strums soften by 2 to 4 dB; the low body doesn't move. It isn't a transient shaper: the whole note softens.",
                    "Au-dessus de 2 kHz, les grattés forts s'adoucissent de 2 à 4 dB ; le corps grave ne bouge pas. Ce n'est pas un réducteur d'attaque : la note entière s'adoucit.",
                    "Por encima de 2 kHz, los rasgueos fuertes se suavizan de 2 a 4 dB; el cuerpo grave no se mueve. No es un reductor de ataque: se suaviza la nota entera."),
         V().amount (2.0f).attackMs (5).releaseMs (80).squash (9.0f, -2.0f)
            .region (0, 100.0f, -1.0f).region (1, 300.0f, -1.0f).region (2, 3500.0f, -2.0f).region (3, 8000.0f, 0.0f)
            .range (60.0f, 20000.0f).quality (0));

    // Hear: the 180-700 Hz pile-up drops 2-2.5 dB, the top of the chords is untouched.
    add ("E-Piano · Clear Low Mids", "Guitar & Keys",
         "electric piano rhodes wurli keys low mids muddy crowded chords",
         swell::tr ("If an electric piano crowds the low mids, load this preset, then lower Low Mids until the vocal and bass get their space back.",
                    "Si un piano électrique encombre le bas-médium, charge ce preset puis baisse Low Mids jusqu'à ce que la voix et la basse retrouvent leur place.",
                    "Si un piano eléctrico satura los medios graves, carga este preset y baja Low Mids hasta que la voz y el bajo recuperen su sitio."),
         swell::tr ("The chords stay warm, but the left hand's 200-700 Hz pile-up clears; the top of the chords doesn't move.",
                    "Les accords restent chauds, mais l'empilement 200-700 Hz de la main gauche se dégage ; le haut des accords ne bouge pas.",
                    "Los acordes siguen cálidos, pero la acumulación de 200-700 Hz de la mano izquierda se despeja; la parte alta de los acordes no se mueve."),
         V().amount (6.0f).attackMs (39).releaseMs (480).squash (3.0f)
            .region (0, 120.0f, -1.0f).region (1, 350.0f, -5.0f).off (2).off (3).trim (1.5f));

    // Hear: the pad dips 1-1.5 dB in 1.4-5 kHz where the voice sits; width and shimmer unchanged.
    add ("Pad · Vocal Pocket", "Guitar & Keys",
         "pad synth strings wide masking vocal space pocket carve",
         swell::tr ("If a pad takes the vocal's place, load this preset on the pad, then lower High Mids until the vocal settles in.",
                    "Si un pad prend la place de la voix, charge ce preset sur le pad puis baisse High Mids jusqu'à ce que la voix s'y pose.",
                    "Si un pad ocupa el lugar de la voz, carga este preset en el pad y baja High Mids hasta que la voz se asiente."),
         swell::tr ("The pad keeps its width and shimmer but steps back slightly in the 1.5-5 kHz zone where the vocal sits.",
                    "Le pad garde sa largeur et son scintillement mais recule légèrement dans la zone 1,5-5 kHz où se place la voix.",
                    "El pad conserva su anchura y su brillo, pero retrocede un poco en la zona de 1,5-5 kHz donde se sitúa la voz."),
         V().amount (7.0f).attackMs (100).releaseMs (1200)
            .off (0).off (1).region (2, 2500.0f, -10.0f).off (3));

    //======================================================================== Cleanup (2)
    // Hear: the 350-1400 Hz cardboard colour drops 2-3 dB, nothing is added elsewhere.
    add ("Voice · Unbox", "Cleanup",
         "boxy box cardboard small room voice spoken colouration coloration honky",
         swell::tr ("If a spoken voice sounds boxy, load this preset, then lower Low Mids until the cardboard colour disappears.",
                    "Si une voix parlée sonne « en boîte », charge ce preset puis baisse Low Mids jusqu'à ce que la couleur carton disparaisse.",
                    "Si una voz hablada suena «en caja», carga este preset y baja Low Mids hasta que desaparezca el color a cartón."),
         swell::tr ("The cardboard colour (400-1400 Hz) drops by 2 to 3 dB and the voice sounds more open; lows and highs are untouched.",
                    "La couleur carton (400-1400 Hz) recule de 2 à 3 dB et la voix paraît plus ouverte ; le grave et l'aigu ne sont pas touchés.",
                    "El color a cartón (400-1400 Hz) baja de 2 a 3 dB y la voz suena más abierta; los graves y los agudos no se tocan."),
         V().amount (7.0f).attackMs (60).releaseMs (760)
            .off (0).region (1, 600.0f, -5.0f).off (2).off (3)
            .range (60.0f, 18000.0f).trim (1.5f));

    // Hear: the 1-3 kHz honk eases about 1-2 dB; no low end is invented below the phone's range.
    add ("Phone Take · Ease Mids", "Cleanup",
         "phone smartphone memo take nasal honk fatiguing mids harsh telephone",
         swell::tr ("If a phone recording is tiring in the mids, load this preset, then lower High Mids until the voice becomes easy to listen to.",
                    "Si une prise au téléphone fatigue dans les médiums, charge ce preset puis baisse High Mids jusqu'à ce que la voix devienne reposante.",
                    "Si una toma grabada con el móvil cansa en los medios, carga este preset y baja High Mids hasta que la voz resulte descansada."),
         swell::tr ("The 1-3 kHz nasal honk softens and the voice is less tiring over time, without adding low end that isn't there.",
                    "Le nasillement 1-3 kHz s'adoucit et la voix fatigue moins sur la durée, sans ajouter de grave qui n'existe pas.",
                    "El tono nasal de 1-3 kHz se suaviza y la voz cansa menos con el tiempo, sin añadir graves que no existen."),
         V().amount (7.0f).attackMs (30).releaseMs (480).squash (3.0f)
            .off (0).region (1, 700.0f, -1.0f).region (2, 1800.0f, -7.0f).region (3, 7000.0f, 0.0f)
            .range (250.0f, 12000.0f).trim (1.0f));

    //======================================================================== Mix Bus (3)
    // Hear: almost nothing on an instant A/B; loud bright passages ease about 1.5 dB over time.
    add ("Mix Bus · Gentle Rebalance", "Mix Bus",
         "mix bus master finished mix subtle gentle rebalance tonal glue",
         swell::tr ("If a finished mix just needs a discreet rebalance, load this preset, then set Amount between 1 and 4.",
                    "Si un mix fini a juste besoin d'un rééquilibrage discret, charge ce preset puis règle Amount entre 1 et 4.",
                    "Si una mezcla terminada solo necesita un reequilibrio discreto, carga este preset y ajusta Amount entre 1 y 4."),
         swell::tr ("On a quick A/B the difference is minimal; over 30 seconds the mix feels more even, no band sticks out and nothing pumps.",
                    "Sur un A/B immédiat la différence est minime ; sur 30 secondes le mix paraît plus égal, aucune bande ne dépasse et rien ne pompe.",
                    "En un A/B inmediato la diferencia es mínima; en 30 segundos la mezcla suena más pareja, ninguna banda sobresale y nada bombea."),
         V().amount (2.0f).attackMs (100).releaseMs (1500).quality (2));

    // Hear: sub jumps into the drop are softened (about 3 dB), everything above 250 Hz untouched.
    add ("Mix Bus · Steady Low End", "Mix Bus",
         "mix bus master low end bass swelling chorus drop sub stable",
         swell::tr ("If the low end of the mix swells when the chorus hits, load this preset, then raise Squash until the chorus entry stays steady in the lows.",
                    "Si le bas du mix gonfle à l'arrivée du refrain, charge ce preset puis monte Squash jusqu'à ce que l'entrée du refrain reste stable dans le grave.",
                    "Si los graves de la mezcla se hinchan al llegar el estribillo, carga este preset y sube Squash hasta que la entrada del estribillo se mantenga estable en los graves."),
         swell::tr ("As the chorus or drop comes in, the sub and bass jumps are softened; the top of the spectrum is untouched. The preset smooths the transition, it doesn't flatten the chorus.",
                    "À l'entrée du refrain ou du drop, les sauts de sub et de basse sont adoucis ; le haut du spectre n'est pas touché. Le preset adoucit la transition, il n'aplatit pas le refrain.",
                    "Al entrar el estribillo o el drop, los saltos de sub y de bajo se suavizan; la parte alta del espectro no se toca. El preset suaviza la transición, no aplana el estribillo."),
         V().amount (1.0f).attackMs (40).releaseMs (600).squash (9.0f, -2.0f)
            .region (0, 90.0f, 0.0f).region (1, 250.0f, 0.0f).off (2).off (3).quality (2));

    // Hear: loud cymbal passages lose about 2 dB at 6-12 kHz, quiet parts barely move.
    add ("Mix Bus · Cymbal Ease", "Mix Bus",
         "mix bus master harsh top end cymbals crash ride fatigue bright",
         swell::tr ("If the top end of the mix gets tiring when the cymbals come in, load this preset, then raise Squash until the crashes stop wearing you out.",
                    "Si l'aigu du mix fatigue quand les cymbales entrent, charge ce preset puis monte Squash jusqu'à ce que les crashs ne fatiguent plus.",
                    "Si los agudos de la mezcla cansan cuando entran los platos, carga este preset y sube Squash hasta que los crashes dejen de cansar."),
         swell::tr ("When the crashes and ride come in, the 6-12 kHz fatigue eases by about 2 dB; quiet passages barely move.",
                    "Quand crashs et ride entrent, la fatigue 6-12 kHz s'adoucit d'environ 2 dB ; les passages calmes bougent à peine.",
                    "Cuando entran los crashes y el ride, la fatiga de 6-12 kHz se suaviza unos 2 dB; los pasajes tranquilos apenas cambian."),
         V().amount (1.0f).attackMs (30).releaseMs (800).squash (2.0f, 2.0f)
            .off (0).off (1).region (2, 5000.0f, 0.0f).region (3, 10000.0f, 0.0f).quality (2));

    return b;
}
} // namespace

const std::vector<FactoryPreset>& bank()
{
    static const std::vector<FactoryPreset> b = makeBank();
    return b;
}

const juce::StringArray& categories()
{
    static const juce::StringArray c { "Vocals", "Bass & 808", "Drums", "Guitar & Keys", "Cleanup", "Mix Bus" };
    return c;
}

juce::String categoryLabel (const juce::String& key)
{
    if (key == "Vocals")        return swell::tr ("Vocals", "Voix", "Voces");
    if (key == "Bass & 808")    return swell::tr ("Bass & 808", "Basse & 808", "Bajo y 808");
    if (key == "Drums")         return swell::tr ("Drums", "Batterie", "Batería");
    if (key == "Guitar & Keys") return swell::tr ("Guitar & Keys", "Guitare & claviers", "Guitarra y teclados");
    if (key == "Cleanup")       return swell::tr ("Cleanup", "Nettoyage", "Limpieza");
    if (key == "Mix Bus")       return swell::tr ("Mix Bus", "Bus mix", "Bus de mezcla");
    if (key == "User")          return swell::tr ("User", "Utilisateur", "Usuario");
    return key;
}

bool matches (const FactoryPreset& p, const juce::String& query)
{
    const auto hay = (p.name + " " + p.category + " " + categoryLabel (p.category) + " " + p.keywords + " " + p.description).toLowerCase();
    juce::StringArray tokens;
    tokens.addTokens (query.toLowerCase(), " \t", "");
    tokens.removeEmptyStrings();
    for (auto& t : tokens)
        if (! hay.contains (t)) return false;
    return true;
}

std::vector<int> search (const juce::String& query, const juce::String& category)
{
    std::vector<int> out;
    const auto& b = bank();
    for (int i = 0; i < (int) b.size(); ++i)
        if ((category.isEmpty() || b[(size_t) i].category == category) && matches (b[(size_t) i], query))
            out.push_back (i);
    return out;
}
} // namespace swell::presets

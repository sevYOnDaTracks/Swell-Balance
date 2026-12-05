#include "FactoryPresets.h"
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
    auto add = [&b] (const char* name, const char* cat, const char* kw, const char* desc, const char* listen, const V& v)
    { b.push_back ({ u8 (name), u8 (cat), u8 (kw), u8 (desc), u8 (listen), v }); };

    // Each entry: what the listener should hear (comment), then the values chosen for it.
    // Measured figures come from the offline renders (equal-loudness band deltas, see docs/DESIGN.md).

    //======================================================================== Vocals (8)
    // Hear: words step forward in 2-5 kHz on a dark lead, vowels keep their weight, S/T no harder.
    add ("SM7B · Open Lead", "Vocals",
         "SM7B Shure dynamic lead rap pop rnb words lyrics intelligibility diction presence clarity dark muffled buried beat",
         "Si les paroles d'un lead au SM7B se perdent derrière le beat alors que le grave est déjà en place, charge ce preset puis monte High Mids jusqu'à ce que chaque mot se suive à bas volume.",
         "Les consonnes et le début des mots ressortent dans le médium-aigu (2-5 kHz) ; le poids des voyelles et le bas restent identiques ; les S et T ne piquent pas davantage.",
         V().amount (6.5f).attackMs (20).releaseMs (150).squash (2.5f, 1.0f)
            .off (0).region (1, 420.0f, 1.5f).region (2, 3000.0f, 5.5f).region (3, 10000.0f, 1.5f)
            .range (90.0f, 18000.0f));

    // Hear: the low bump on loaded syllables flattens (about 3 dB), light passages keep their body, highs untouched.
    add ("SM7B · Close Mic Control", "Vocals",
         "SM7B Shure dynamic close mic proximity effect boomy vowels low end swelling syllables steady body lows low mids",
         "Si le bas gonfle sur les syllabes appuyées quand la voix colle au SM7B, charge ce preset puis monte Squash jusqu'à ce que le grave se stabilise.",
         "Les syllabes chargées perdent leur bosse dans le bas (120-400 Hz) pendant que les passages légers gardent leur corps ; l'aigu n'est pas touché et la prise ne s'amincit pas.",
         V().amount (8.0f).attackMs (20).releaseMs (300).squash (8.0f, -1.0f)
            .region (0, 180.0f, 2.0f).region (1, 350.0f, 1.0f).off (2).off (3)
            .range (70.0f, 20000.0f));

    // Hear: the flow sits in front of a dense beat, presence follows every syllable, lows leave room for the 808.
    add ("Rap Lead · Dense Beat", "Vocals",
         "rap lead vocal dense busy beat cut through words fast flow drill trap",
         "Si un lead rap disparaît dans un beat chargé, charge ce preset puis monte Amount jusqu'à ce que le flow passe devant sans durcir.",
         "Chaque syllabe garde la même netteté dans un beat plein : la présence suit le débit, le bas laisse de la place à la 808 et aux kicks.",
         V().amount (7.0f).attackMs (14).releaseMs (100).squash (3.0f)
            .region (0, 120.0f, -2.0f).region (1, 450.0f, -1.0f).region (2, 2800.0f, 4.0f).region (3, 9000.0f, 1.0f)
            .range (70.0f, 18000.0f));

    // Hear: loud phrases lose a little low-mid weight, breaths and quiet tails are left at their level.
    add ("R&B Intimate · Keep Breath", "Vocals",
         "rnb r&b intimate soft vocal breath breathy airy close smooth whisper",
         "Si une voix R&B intime doit rester douce et garder son souffle, charge ce preset puis règle Highs pour doser l'air.",
         "La voix reste proche et lisse : seules les phrases fortes sont légèrement retenues, les respirations et les fins de phrase gardent leur niveau.",
         V().amount (3.0f).attackMs (150).releaseMs (1500)
            .region (0, 110.0f, 0.0f).region (1, 400.0f, -1.0f).region (2, 2500.0f, -0.5f).region (3, 11000.0f, 2.0f)
            .range (70.0f, 20000.0f));

    // Hear: the 3-5 kHz bite rounds off by 2-3 dB, a little more on loud notes; nothing below 1 kHz moves.
    add ("Chorus Edge Tamer", "Vocals",
         "sung vocal chorus harsh hard high mids belting shouty edge singer",
         "Si une voix chantée devient dure dans les refrains, charge ce preset puis monte Squash jusqu'à ce que les notes fortes s'arrondissent.",
         "La morsure 3-5 kHz s'arrondit de 2 à 3 dB, un peu plus sur les notes fortes ; les couplets sont aussi légèrement adoucis, le bas et le corps ne bougent pas.",
         V().amount (6.0f).attackMs (30).releaseMs (300).squash (3.0f, 1.0f)
            .off (0).off (1).region (2, 3500.0f, 3.0f).off (3));

    // Hear: doubles get a little darker and about 1.5 dB quieter, so they sit behind the lead; width unchanged.
    // Measured in the beat: at equal loudness the lead/doubles ratio barely moves, the tuck comes from the level drop.
    add ("Doubles · Make Room", "Vocals",
         "doubles double tracks backing stereo masking lead behind tuck blend",
         "Si les doublures masquent le lead, charge ce preset sur leur bus puis baisse High Mids jusqu'à ce que le lead repasse devant.",
         "Les doublures perdent un peu d'aigu et environ 1,5 dB, et passent derrière le lead ; leur largeur stéréo reste la même. L'effet vient surtout de ce recul : si le lead reste masqué, baisse aussi le fader des doublures.",
         V().amount (8.0f).attackMs (39).releaseMs (300).squash (2.0f)
            .region (0, 150.0f, -2.0f).region (1, 500.0f, -1.5f).region (2, 3000.0f, -10.0f).region (3, 9000.0f, -4.0f)
            .range (90.0f, 20000.0f).independent());

    // Hear: the 150-700 Hz build-up of the stack drops 1-2 dB, the stack stays wide and the top a bit clearer.
    add ("Stacked Harmonies · Thin Out", "Vocals",
         "harmonies stacks stacked choir backing thick muddy low mids build up",
         "Si un empilement d'harmonies s'épaissit quand toutes les voix entrent, charge ce preset puis baisse Low Mids jusqu'à ce que l'empilement respire.",
         "L'empilement reste large et plein, mais le bas-médium ne s'agglutine plus quand les voix s'additionnent.",
         V().amount (6.0f).attackMs (60).releaseMs (700).squash (4.0f)
            .region (0, 140.0f, -2.0f).region (1, 350.0f, -3.0f).region (2, 2500.0f, 0.0f).region (3, 10000.0f, 1.0f)
            .range (80.0f, 20000.0f).trim (1.0f));

    // Hear: phrases recorded off-axis get their top back, the tone gap between phrases is halved.
    add ("Spoken · Steady Tone", "Vocals",
         "spoken voice podcast voiceover narration timbre changes distance off axis consistent",
         "Si le timbre d'une voix parlée change d'une phrase à l'autre, charge ce preset puis monte Amount jusqu'à ce que les phrases sonnent pareil.",
         "D'une phrase à l'autre, l'écart de timbre se réduit nettement, comme si la personne s'était moins éloignée du micro.",
         V().amount (7.0f).attackMs (150).releaseMs (1200)
            .region (0, 120.0f, 0.0f).region (1, 500.0f, 0.0f).region (2, 2500.0f, 1.0f).region (3, 8000.0f, 0.0f)
            .range (70.0f, 16000.0f));

    //======================================================================== Bass & 808 (4)
    // Hear: the note that jumps out comes down toward the others (note-to-note spread about a third smaller).
    add ("808 · Even Notes", "Bass & 808",
         "808 bass sub notes uneven dominant note jumps out boom trap drill",
         "Si certaines notes de la 808 ressortent plus fort que les autres, charge ce preset puis monte Squash jusqu'à ce que toutes les notes pèsent pareil.",
         "La note qui sautait au visage redescend vers les autres et ne couvre plus le reste de la ligne ; le sub garde sa profondeur.",
         V().amount (1.0f).attackMs (20).releaseMs (300).squash (6.0f)
            .region (0, 60.0f, 0.0f).region (1, 300.0f, 0.0f).off (2).off (3)
            .range (25.0f, 2000.0f).trim (2.0f));

    // Hear: existing 808 harmonics (350 Hz-3 kHz) rise about 2 dB so notes read on phones; a pure sine barely changes.
    add ("808 · Small Speaker Lift", "Bass & 808",
         "808 bass harmonics small speakers phone laptop earbuds translation audible",
         "Si la 808 disparaît sur téléphone alors qu'elle a déjà des harmoniques, charge ce preset puis monte Low Mids ; il ne crée aucune harmonique, une sinusoïde pure doit d'abord être saturée.",
         "Sur petits haut-parleurs, les notes deviennent plus lisibles car leurs harmoniques déjà présentes montent d'environ 2 dB ; le sub ne bouge pas.",
         V().amount (7.0f).attackMs (30).releaseMs (300)
            .region (0, 60.0f, 3.0f).region (1, 400.0f, 7.0f).region (2, 1200.0f, 4.0f).off (3)
            .range (30.0f, 5000.0f));

    // Hear: loud and soft notes of a DI line get closer (note level spread about 20 % smaller).
    add ("DI Bass · Even Out", "Bass & 808",
         "bass DI direct electric bass uneven notes strings fingers inconsistent",
         "Si une basse DI varie d'une note ou d'une corde à l'autre, charge ce preset puis monte Squash jusqu'à ce que la ligne soit régulière.",
         "Les notes trop fortes se rapprochent des autres et la ligne paraît plus régulière, sans changer le timbre de la basse.",
         V().amount (2.0f).attackMs (8).releaseMs (150).squash (10.0f, -3.0f)
            .region (0, 80.0f, 0.0f).region (1, 400.0f, 0.0f).region (2, 1500.0f, 0.0f).off (3)
            .range (30.0f, 5000.0f));

    // Hear: only the 180-700 Hz part of the bass drops about 1.5 dB; sub and weight stay put.
    add ("Bass · Clear the Vocal", "Bass & 808",
         "bass round warm masking vocal low mids chest room for voice",
         "Si une basse ronde masque le bas de la voix, charge ce preset sur la basse puis baisse Low Mids jusqu'à ce que le corps de la voix revienne.",
         "La basse garde son sub et son poids, mais la zone 200-700 Hz se libère et la poitrine de la voix réapparaît.",
         V().amount (7.0f).attackMs (39).releaseMs (300).squash (2.0f)
            .off (0).region (1, 300.0f, -8.0f).off (2).off (3)
            .range (25.0f, 5000.0f));

    //======================================================================== Drums (4)
    // Hear: the first hit is untouched, the ringing low tail is about 1 dB shorter/lower.
    add ("Kick · Short Boom", "Drums",
         "kick drum resonance ringing boom tail long decay tight",
         "Si la résonance du kick traîne après l'impact, charge ce preset puis monte Amount jusqu'à ce que le boom se resserre.",
         "Le premier impact reste entier ; la résonance grave qui traîne descend légèrement et le kick paraît un peu plus court. Effet discret : écoute la queue, pas l'attaque.",
         V().amount (8.0f).attackMs (120).releaseMs (120)
            .region (0, 60.0f, -3.0f).off (1).off (2).off (3)
            .range (25.0f, 16000.0f).quality (0));

    // Hear: the 150-700 Hz body of a thin snare rises about 2 dB, the crack stays the same.
    add ("Snare · Fill the Body", "Drums",
         "snare thin body weak fat fill crack",
         "Si la caisse claire manque de corps, charge ce preset puis monte Low Mids jusqu'à ce qu'elle s'épaississe sans perdre son claquant.",
         "La caisse claire s'épaissit autour de 200 Hz, son claquant reste le même ; seule la fondamentale déjà présente monte.",
         V().amount (7.0f).attackMs (20).releaseMs (230).squash (2.0f)
            .region (0, 90.0f, -2.0f).region (1, 220.0f, 8.0f).region (2, 3500.0f, -1.0f).region (3, 9000.0f, 0.0f));

    // Hear: accented hats come down about 3 dB, soft hits stay at their level, so the groove evens out.
    add ("Hats · Soft Accents", "Drums",
         "hi hat hihat hats cymbal harsh accents sharp piercing",
         "Si les accents de charleston piquent, charge ce preset puis monte Squash jusqu'à ce que les coups forts ne dépassent plus.",
         "Les coups accentués perdent leur piqûre, les coups légers et le groove restent identiques.",
         V().amount (4.0f).attackMs (5).releaseMs (80).squash (10.0f, -4.0f)
            .off (0).off (1).region (2, 5000.0f, 0.0f).region (3, 10000.0f, 0.0f)
            .range (2000.0f, 20000.0f).quality (0));

    // Hear: the boom between hits tightens (body about 1.5 dB lower), attacks keep their level.
    add ("Drum Bus · Tight Lows", "Drums",
         "drum bus drums group boom boomy body tight lows sustain room",
         "Si le bus batterie traîne et gonfle dans le bas entre les coups, charge ce preset puis règle Mix pour doser le resserrement.",
         "Le corps grave qui suit chaque coup se resserre ; l'attaque garde son niveau. Ce preset n'ajoute pas de punch, il retire du gonflement.",
         V().amount (3.0f).attackMs (60).releaseMs (230).squash (4.0f, -1.0f).mix (70.0f));

    //======================================================================== Guitar & Keys (3)
    // Hear: bright strums lose 2-4 dB above 2 kHz on loud passages; the low body is unchanged.
    add ("Acoustic · Smooth Strums", "Guitar & Keys",
         "acoustic guitar pick strum strumming bright harsh brittle top end",
         "Si une guitare acoustique devient brillante et cassante sur les grattés forts, charge ce preset puis monte Squash jusqu'à ce que l'aigu s'adoucisse.",
         "Au-dessus de 2 kHz, les grattés forts s'adoucissent de 2 à 4 dB ; le corps grave ne bouge pas. Ce n'est pas un réducteur d'attaque : la note entière s'adoucit.",
         V().amount (2.0f).attackMs (5).releaseMs (80).squash (9.0f, -2.0f)
            .region (0, 100.0f, -1.0f).region (1, 300.0f, -1.0f).region (2, 3500.0f, -2.0f).region (3, 8000.0f, 0.0f)
            .range (60.0f, 20000.0f).quality (0));

    // Hear: the 180-700 Hz pile-up drops 2-2.5 dB, the top of the chords is untouched.
    add ("E-Piano · Clear Low Mids", "Guitar & Keys",
         "electric piano rhodes wurli keys low mids muddy crowded chords",
         "Si un piano électrique encombre le bas-médium, charge ce preset puis baisse Low Mids jusqu'à ce que la voix et la basse retrouvent leur place.",
         "Les accords restent chauds, mais l'empilement 200-700 Hz de la main gauche se dégage ; le haut des accords ne bouge pas.",
         V().amount (6.0f).attackMs (39).releaseMs (480).squash (3.0f)
            .region (0, 120.0f, -1.0f).region (1, 350.0f, -5.0f).off (2).off (3).trim (1.5f));

    // Hear: the pad dips 1-1.5 dB in 1.4-5 kHz where the voice sits; width and shimmer unchanged.
    add ("Pad · Vocal Pocket", "Guitar & Keys",
         "pad synth strings wide masking vocal space pocket carve",
         "Si un pad prend la place de la voix, charge ce preset sur le pad puis baisse High Mids jusqu'à ce que la voix s'y pose.",
         "Le pad garde sa largeur et son scintillement mais recule légèrement dans la zone 1,5-5 kHz où se place la voix.",
         V().amount (7.0f).attackMs (100).releaseMs (1200)
            .off (0).off (1).region (2, 2500.0f, -10.0f).off (3));

    //======================================================================== Cleanup (2)
    // Hear: the 350-1400 Hz cardboard colour drops 2-3 dB, nothing is added elsewhere.
    add ("Voice · Unbox", "Cleanup",
         "boxy box cardboard small room voice spoken colouration coloration honky",
         "Si une voix parlée sonne « en boîte », charge ce preset puis baisse Low Mids jusqu'à ce que la couleur carton disparaisse.",
         "La couleur carton (400-1400 Hz) recule de 2 à 3 dB et la voix paraît plus ouverte ; le grave et l'aigu ne sont pas touchés.",
         V().amount (7.0f).attackMs (60).releaseMs (760)
            .off (0).region (1, 600.0f, -5.0f).off (2).off (3)
            .range (60.0f, 18000.0f).trim (1.5f));

    // Hear: the 1-3 kHz honk eases about 1-2 dB; no low end is invented below the phone's range.
    add ("Phone Take · Ease Mids", "Cleanup",
         "phone smartphone memo take nasal honk fatiguing mids harsh telephone",
         "Si une prise au téléphone fatigue dans les médiums, charge ce preset puis baisse High Mids jusqu'à ce que la voix devienne reposante.",
         "Le nasillement 1-3 kHz s'adoucit et la voix fatigue moins sur la durée, sans ajouter de grave qui n'existe pas.",
         V().amount (7.0f).attackMs (30).releaseMs (480).squash (3.0f)
            .off (0).region (1, 700.0f, -1.0f).region (2, 1800.0f, -7.0f).region (3, 7000.0f, 0.0f)
            .range (250.0f, 12000.0f).trim (1.0f));

    //======================================================================== Mix Bus (3)
    // Hear: almost nothing on an instant A/B; loud bright passages ease about 1.5 dB over time.
    add ("Mix Bus · Gentle Rebalance", "Mix Bus",
         "mix bus master finished mix subtle gentle rebalance tonal glue",
         "Si un mix fini a juste besoin d'un rééquilibrage discret, charge ce preset puis règle Amount entre 1 et 4.",
         "Sur un A/B immédiat la différence est minime ; sur 30 secondes le mix paraît plus égal, aucune bande ne dépasse et rien ne pompe.",
         V().amount (2.0f).attackMs (100).releaseMs (1500).quality (2));

    // Hear: sub jumps into the drop are softened (about 3 dB), everything above 250 Hz untouched.
    add ("Mix Bus · Steady Low End", "Mix Bus",
         "mix bus master low end bass swelling chorus drop sub stable",
         "Si le bas du mix gonfle à l'arrivée du refrain, charge ce preset puis monte Squash jusqu'à ce que l'entrée du refrain reste stable dans le grave.",
         "À l'entrée du refrain ou du drop, les sauts de sub et de basse sont adoucis ; le haut du spectre n'est pas touché. Le preset adoucit la transition, il n'aplatit pas le refrain.",
         V().amount (1.0f).attackMs (40).releaseMs (600).squash (9.0f, -2.0f)
            .region (0, 90.0f, 0.0f).region (1, 250.0f, 0.0f).off (2).off (3).quality (2));

    // Hear: loud cymbal passages lose about 2 dB at 6-12 kHz, quiet parts barely move.
    add ("Mix Bus · Cymbal Ease", "Mix Bus",
         "mix bus master harsh top end cymbals crash ride fatigue bright",
         "Si l'aigu du mix fatigue quand les cymbales entrent, charge ce preset puis monte Squash jusqu'à ce que les crashs ne fatiguent plus.",
         "Quand crashs et ride entrent, la fatigue 6-12 kHz s'adoucit d'environ 2 dB ; les passages calmes bougent à peine.",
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

bool matches (const FactoryPreset& p, const juce::String& query)
{
    const auto hay = (p.name + " " + p.category + " " + p.keywords + " " + p.description).toLowerCase();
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

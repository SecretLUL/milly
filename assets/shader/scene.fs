#version 330

// Licht einer Sonne mit Schattenwurf (Shadow-Mapping).
// Vorlage: raylib-Beispiel "shaders_shadowmap_rendering" (zlib-Lizenz).

in vec3 fragPosition;
in vec3 fragNormale;
in vec3 fragFarbe;
in float fragArt;               // 0 leuchtend, 1 normal, 2 Map mit Raster, 3 warm (Figuren), 4-8 Tarnmuster,
                                // 10 bis 10.9 normal und zum Teil ausgeblendet (M5a)
in vec3 fragLokal;              // Ort im Quader in Metern (fuer Tarnmuster)
in vec3 fragLokalNormale;

uniform vec3 lichtRichtung;     // Richtung, in die das Sonnenlicht faellt
uniform vec3 lichtFarbe;
uniform vec3 himmelFarbe;       // Grundhelligkeit von oben
uniform vec3 bodenFarbe;        // Grundhelligkeit von unten
uniform vec3 augPosition;
uniform vec3 nebelFarbe;
uniform float nebelDichte;

uniform mat4 lichtSichtProjektion;
uniform sampler2D schattenKarte;
uniform float schattenTexel;       // 1 / Aufloesung der Schattenkarte
uniform float schattenWeltTexel;   // Groesse eines Schatten-Texels in Metern
uniform mat4 lichtSichtProjektionFern;
uniform sampler2D schattenKarteFern;
uniform float schattenTexelFern;
uniform float schattenWeltTexelFern;
uniform float fernSchattenAn;      // 1 = Fern-Schatten aktiv (M5b, Schritt 7)

uniform float waermebild;       // 1 = Waermebild-Optik: graues Bild, warme Quader leuchten
uniform vec3 lampeOrt;          // Taschenlampe an der Waffe
uniform vec3 lampeRichtung;
uniform float lampeStaerke;     // 0 = aus

// Kurze Lichtblitze von Muendungsfeuer und Explosionen (M5b, Schritt 7, bis zu 8 gleichzeitig).
uniform int punktLichterAnzahl;
uniform vec4 punktLichtOrtRadius[8]; // xyz = Ort, w = Radius
uniform vec4 punktLichtFarbe[8];     // rgb = lineare Farbe * Staerke

// Dynamische Gegner-/Mitspieler-Taschenlampen im Stromausfall (0 Kosten, wenn gegnerLampenAnzahl == 0).
uniform int gegnerLampenAnzahl;
uniform vec4 gegnerLampeOrtWeite[6];    // xyz = Ort, w = Reichweite
uniform vec4 gegnerLampeRichtStaerke[6]; // xyz = normierte Richtung, w = Staerke
uniform vec4 gegnerLampeFarbe[6];       // rgb = lineare Farbe, w = cos(Aussenwinkel)

// Waffenraum & animierte/reaktive Waffen-Skins (21..51).
uniform mat4 waffenInvers;
uniform float waffenMusterAn;
uniform float skinZeit;              // Animationszeit in Sekunden
uniform float skinHitze;             // 0..1 Waffen-Hitze (Ueberhitzt)
uniform float skinStufe;             // 0..1 Kill-Stufe (Serien-Energie)
uniform float skinZielen;            // 0..1 Zielanteil (daempft HDR-Leuchten im Visier)

out vec4 finalColor;

float schattenAusKarte(sampler2D karte, mat4 vp, float texel, float normalVersatz, float tiefenFaktor, vec3 normale, float nl)
{
    vec4 imLicht = vp*vec4(fragPosition + normale*normalVersatz, 1.0);
    vec3 k = imLicht.xyz/imLicht.w;
    k = k*0.5 + 0.5;
    if (k.x <= 0.0 || k.x >= 1.0 || k.y <= 0.0 || k.y >= 1.0 || k.z >= 1.0) return -1.0;

    float versatz = max(tiefenFaktor*(1.0 - nl), 0.0003);
    float summe = 0.0;
    for (int x = -1; x <= 1; x++)
    {
        for (int y = -1; y <= 1; y++)
        {
            float tiefe = texture(karte, k.xy + vec2(x, y)*texel).r;
            if (k.z - versatz > tiefe) summe += 1.0;
        }
    }
    return summe/9.0;
}

float schattenAnteil(vec3 normale, float nl)
{
    float versatzNah = max(schattenWeltTexel*1.5*(1.15 - 0.65*nl), 0.025);
    vec4 imLichtNah = lichtSichtProjektion*vec4(fragPosition + normale*versatzNah, 1.0);
    vec3 kNah = (imLichtNah.xyz/imLichtNah.w)*0.5 + 0.5;
    float randAbstand = min(min(kNah.x, 1.0 - kNah.x), min(kNah.y, 1.0 - kNah.y));

    bool inNah = randAbstand > 0.0 && kNah.z < 1.0;
    float nah = inNah ? schattenAusKarte(schattenKarte, lichtSichtProjektion, schattenTexel, versatzNah, 0.0012, normale, nl) : -1.0;

    if (fernSchattenAn < 0.5) return max(nah, 0.0);

    // Innerhalb der Nah-Kaskade mit weichem Uebergang am aeusseren 10%-Rand zur Fern-Kaskade.
    if (nah >= 0.0 && randAbstand >= 0.10) return nah;

    float versatzFern = max(schattenWeltTexelFern*1.6*(1.15 - 0.65*nl), 0.08);
    float fern = schattenAusKarte(schattenKarteFern, lichtSichtProjektionFern, schattenTexelFern, versatzFern, 0.0016, normale, nl);
    if (nah < 0.0) return max(fern, 0.0);
    if (fern < 0.0) return nah;
    float misch = clamp(randAbstand/0.10, 0.0, 1.0);
    return mix(fern, nah, misch);
}

// Raster der grauen Testmap: Linien alle 1 m, kraeftigere alle 5 m, dazu ein
// dezentes Schachbrett. So sieht man Groessen und die eigene Bewegung.
float rasterFaktor(vec3 normale, float abstand)
{
    vec3 n = abs(normale);
    vec2 uv = (n.y > n.x && n.y > n.z) ? fragPosition.xz : ((n.x > n.z) ? fragPosition.zy : fragPosition.xy);
    uv += vec2(0.5); // Linien liegen bei x,5 Metern: so laeuft keine genau durch die Mitte der Map

    vec2 breite = max(fwidth(uv), vec2(0.0005));
    vec2 nah1 = abs(fract(uv - 0.5) - 0.5)/breite;            // Abstand zur naechsten 1-m-Linie in Pixeln
    vec2 nah5 = abs(fract(uv/5.0 - 0.5) - 0.5)*5.0/breite;    // ... zur naechsten 5-m-Linie
    float linie1 = 1.0 - clamp(min(nah1.x, nah1.y) - 0.3, 0.0, 1.0);
    float linie5 = 1.0 - clamp(min(nah5.x, nah5.y) - 0.9, 0.0, 1.0);

    // In der Ferne ausblenden, sonst flimmert das Raster.
    float fein = clamp(1.0 - abstand/45.0, 0.0, 1.0);
    float grob = clamp(1.0 - abstand/140.0, 0.0, 1.0);
    float feld = mod(floor(uv.x) + floor(uv.y), 2.0);

    float faktor = 1.0 - 0.035*feld*fein;
    faktor *= 1.0 - 0.14*linie1*fein;
    faktor *= 1.0 - 0.22*linie5*grob;
    return faktor;
}

// --- Tarnmuster (M4b): Flecken, Streifen, Pixel, Gold, Diamant ---------------------
// Alles haengt nur vom Ort im Quader ab (nicht von der Zeit): Das Bild ist bei
// jedem Lauf gleich, und das Muster bewegt sich mit der Waffe.
float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx)*0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y)*p3.z);
}

vec3 hash32(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx)*vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yzz)*p3.zyx);
}

float rauschen(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f*f*(3.0 - 2.0*f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);
}

float fbm(vec2 p)
{
    return 0.55*rauschen(p) + 0.30*rauschen(p*2.03 + 7.1) + 0.15*rauschen(p*4.11 + 3.3);
}

// Flaeche des Quaders als 2D-Koordinaten (in Metern), je nach Seite.
vec2 musterFlaeche()
{
    vec3 n = abs(fragLokalNormale);
    if (n.x > n.y && n.x > n.z) return fragLokal.zy;
    if (n.y > n.z) return fragLokal.xz;
    return fragLokal.xy;
}

vec3 musterFarbe(vec3 grund, float art)
{
    vec2 p = musterFlaeche();
    if (art < 4.5)
    {
        // Flecken: grosse braune und kleinere schwarze Flecken.
        vec2 uv = p/0.032;
        vec3 farbe = grund;
        if (fbm(uv) > 0.56) farbe = mix(grund, vec3(0.16, 0.10, 0.05), 0.75);
        if (fbm(uv*1.35 + 11.0) > 0.64) farbe = vec3(0.025, 0.025, 0.022);
        return farbe;
    }
    if (art < 5.5)
    {
        // Streifen: dunkle, unregelmaessige Querstreifen.
        vec2 uv = p/0.030;
        float w = uv.x*0.85 + uv.y*0.25 + 1.8*fbm(uv*0.45);
        float streifen = fract(w*0.5);
        vec3 farbe = grund;
        if (streifen < 0.30) farbe = vec3(0.02, 0.02, 0.018);
        else if (streifen < 0.42) farbe = mix(grund, vec3(0.12, 0.09, 0.04), 0.7);
        return farbe;
    }
    if (art < 6.5)
    {
        // Pixel: kleine Quadrate in vier Grautoenen, in Gruppen.
        vec2 zelle = floor(p/0.0065);
        float v = 0.65*rauschen(zelle*0.22) + 0.35*hash12(zelle);
        if (v < 0.36) return grund*0.40;
        if (v < 0.58) return grund;
        if (v < 0.76) return min(grund*1.35, vec3(1.0));
        return grund*0.68;
    }
    return grund;
}

// Gold und Diamant glaenzen: Spiegelung von Himmel und Sonne (ohne Zeit, also ruhig).
vec3 glanzFarbe(vec3 grund, float art, vec3 normale, vec3 zumLicht, float schatten, vec3 umgebung)
{
    vec3 zumAuge = normalize(augPosition - fragPosition);
    if (art < 7.5)
    {
        // Gold: gebuerstetes, poliertes Metall. Eine helle Spiegelung des Horizonts laeuft ueber die Flaechen.
        float buerste = 0.88 + 0.12*rauschen(vec2(fragLokal.z*260.0, (fragLokal.x + fragLokal.y)*30.0));
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.05)/0.20, 2.0));
        vec3 himmel = mix(vec3(0.10, 0.06, 0.01), vec3(1.0, 0.93, 0.72), smoothstep(-0.30, 0.65, r.y)) + vec3(1.0, 0.90, 0.60)*0.9*horizont;
        float fresnel = pow(1.0 - max(dot(normale, zumAuge), 0.0), 3.0);
        float nl = max(dot(normale, zumLicht), 0.0);
        float glanz = pow(max(dot(reflect(-zumLicht, normale), zumAuge), 0.0), 40.0);
        vec3 farbe = grund*buerste*(0.20*umgebung + 0.35*nl*(1.0 - schatten)) + grund*buerste*himmel*(0.95 + 0.6*fresnel);
        farbe += vec3(1.0, 0.90, 0.62)*glanz*2.6*(1.0 - 0.7*schatten);
        return farbe;
    }
    // Diamant: kleine Facetten, jede spiegelt anders (hell und dunkel), dazu Glanzpunkte mit leichtem Farbschimmer.
    vec2 p = musterFlaeche()/0.010;
    vec2 zelle = floor(p + vec2(0.5*floor(mod(floor(p.y), 2.0)), 0.0)); // versetzte Reihen wie geschliffene Steine
    vec3 zufall = hash32(zelle);
    vec3 facette = normalize(normale + (zufall - 0.5)*0.8);
    float nl = max(dot(facette, zumLicht), 0.0);
    float glanz = pow(max(dot(reflect(-zumLicht, facette), zumAuge), 0.0), 36.0);
    float funkeln = smoothstep(0.90, 0.99, dot(facette, zumAuge));
    vec3 regenbogen = 0.5 + 0.5*cos(6.2832*(zufall.x + vec3(0.0, 0.33, 0.67)));
    vec3 r = reflect(-zumAuge, facette);
    vec3 himmel = mix(vec3(0.35, 0.42, 0.52), vec3(1.0), smoothstep(-0.4, 0.7, r.y));
    vec3 farbe = (grund*(0.35*umgebung + 0.40*nl*(1.0 - schatten)) + himmel*grund*0.80)*(0.65 + 0.70*zufall.y);
    farbe += mix(vec3(1.0), regenbogen, 0.35)*(glanz*2.6*(1.0 - 0.6*schatten) + funkeln*1.1);
    return farbe;
}

// Schwelle fuer das Ausblenden (M5a): ein festes 4x4-Punktmuster. Ein Pixel faellt weg, wenn seine
// Schwelle unter dem ausgeblendeten Anteil liegt. Ohne Durchsichtigkeit stimmen Schatten und Reihenfolge.
float ausblendSchwelle(vec2 pixel)
{
    const float muster[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    int x = int(mod(pixel.x, 4.0));
    int y = int(mod(pixel.y, 4.0));
    return (muster[x + 4*y] + 0.5)/16.0;
}

// --- Prozedurale Welt-Oberflaechen fuer das Industriegelaende (M5b, Schritt 8) ----------
vec2 weltUv(vec3 normale)
{
    vec3 n = abs(normale);
    if (n.y > n.x && n.y > n.z) return fragPosition.xz;
    if (n.x > n.z) return vec2(fragPosition.z, fragPosition.y);
    return vec2(fragPosition.x, fragPosition.y);
}

void wendeWeltOberflaecheAn(float art, float abstand, inout vec3 grundfarbe, inout vec3 normale,
                            out float glanzStaerke, out float glanzExp)
{
    glanzStaerke = 0.0;
    glanzExp = 24.0;
    vec2 p = weltUv(normale);
    float fein = clamp(1.0 - abstand/45.0, 0.0, 1.0);
    float mittel = clamp(1.0 - abstand/110.0, 0.0, 1.0);

    if (art < 12.5)
    {
        // 12: Asphalt mit Koernung, Wetterflecken und Industrie-Markierungen.
        float flecken = fbm(p*0.18 + vec2(3.1, 7.4));
        float mittelKorn = fbm(p*1.4 + vec2(11.0, 2.5));
        float korn = rauschen(p*16.0);
        vec3 f = grundfarbe*(0.82 + 0.24*flecken + 0.12*(mittelKorn - 0.5)*mittel + 0.11*(korn - 0.5)*fein);
        // Subtile Asphalt-Fugen / Risse
        float riss = abs(fbm(p*0.75 + vec2(21.3, 4.7)) - 0.5);
        f *= mix(0.93, 1.0, smoothstep(0.006, 0.024, riss));

        // Aufgemalte Markierungen innerhalb des Gelaendes (|x| < 59.5, |z| < 44.5)
        if (abs(normale.y) > 0.7 && abs(fragPosition.x) < 59.5 && abs(fragPosition.z) < 44.5)
        {
            float abnutzung = smoothstep(0.28, 0.65, fbm(p*1.1 + vec2(5.2, 9.1)));
            // Gelb-schwarze Warnzone vor dem grossen Hallentor (x -10.3..-1.7, z -15..-13.2)
            bool torZone = fragPosition.x > -10.3 && fragPosition.x < -1.7 && fragPosition.z > -15.0 && fragPosition.z < -13.2;
            // Warnstreifen entlang der Verladerampe (x -54..-24, z 28.7..30.0)
            bool rampeZone = fragPosition.x > -54.0 && fragPosition.x < -24.0 && fragPosition.z > 28.7 && fragPosition.z < 30.0;
            if (torZone || rampeZone)
            {
                float streifen = fract((fragPosition.x + fragPosition.z)*1.1);
                vec3 warn = streifen < 0.5 ? vec3(0.68, 0.44, 0.04) : vec3(0.04, 0.04, 0.04);
                f = mix(f, warn, 0.78*abnutzung);
            }
            // Gedaempfte weisse Fahrbahn-Leitlinien durch den Hof (Nord-Sued und Ost-West)
            bool mittelSpur = (abs(fragPosition.x - 23.0) < 0.14 && fragPosition.z > -44.0 && fragPosition.z < 20.0) ||
                              (abs(fragPosition.z - 6.0) < 0.14 && fragPosition.x > -59.0 && fragPosition.x < 25.0) ||
                              (abs(fragPosition.x + 5.0) < 0.14 && fragPosition.z > 6.0 && fragPosition.z < 44.0) ||
                              (abs(fragPosition.z - 19.0) < 0.14 && fragPosition.x > 20.0 && fragPosition.x < 59.0);
            float strich = step(0.45, fract((fragPosition.x + fragPosition.z)*0.22));
            if (mittelSpur && strich > 0.5)
            {
                f = mix(f, vec3(0.58, 0.56, 0.52), 0.62*abnutzung);
            }
            // Gelbe Randlinie um den zentralen Hofplatz (x -14..12, z -10..14)
            bool hofRahmen = ((abs(abs(fragPosition.x + 1.0) - 13.0) < 0.12 && fragPosition.z > -10.0 && fragPosition.z < 14.0) ||
                              (abs(fragPosition.z - 14.0) < 0.12 && fragPosition.x > -14.0 && fragPosition.x < 12.0));
            if (hofRahmen)
            {
                f = mix(f, vec3(0.62, 0.42, 0.05), 0.65*abnutzung);
            }
        }
        grundfarbe = f;
        glanzStaerke = 0.09;
        glanzExp = 18.0;
    }
    else if (art < 13.5)
    {
        // 13: Beton mit Schalungsfugen, Platten-Variation, Regenlaeufern und Schmutzsockel.
        vec2 platte = floor(vec2(p.x/2.5, p.y/1.5));
        vec2 inPlatte = fract(vec2(p.x/2.5, p.y/1.5));
        float pTon = 0.93 + 0.14*hash12(platte);
        vec2 rand = min(inPlatte, 1.0 - inPlatte)*vec2(2.5, 1.5);
        float fuge = smoothstep(0.012, 0.032, min(rand.x, rand.y));
        float korn = fbm(p*2.6 + vec2(4.1, 8.3));
        float regen = fbm(vec2(p.x*1.6, p.y*0.20) + vec2(1.7, 3.2));
        float sockel = smoothstep(0.0, 0.85, fragPosition.y);
        vec3 f = grundfarbe*pTon*(0.84 + 0.24*korn*mittel + 0.10*(regen - 0.5));
        f *= mix(0.76, 1.0, mix(1.0, fuge, mittel));
        f *= mix(0.78, 1.0, sockel);
        grundfarbe = f;
        glanzStaerke = 0.04;
        glanzExp = 12.0;
    }
    else if (art < 14.5)
    {
        // 14: Wellblech mit plastischen vertikalen Rippen und leichtem Kantenrost.
        float welle = sin(p.x*28.0);
        float welleAbl = cos(p.x*28.0);
        float streifen = 0.86 + 0.18*welle*mittel;
        if (abs(normale.y) < 0.7)
        {
            vec3 quer = normalize(cross(vec3(0.0, 1.0, 0.0), normale));
            normale = normalize(normale + quer*(welleAbl*0.26*mittel));
        }
        float rostMaske = smoothstep(0.56, 0.78, fbm(p*1.1 + vec2(9.2, 3.4)))*(1.0 - smoothstep(0.0, 1.4, fract(fragPosition.y/2.6)*2.6)*0.55);
        vec3 rost = vec3(0.20, 0.065, 0.022);
        grundfarbe = mix(grundfarbe*streifen, rost, rostMaske*0.65);
        glanzStaerke = mix(0.28, 0.05, rostMaske);
        glanzExp = 28.0;
    }
    else if (art < 15.5)
    {
        // 15: Gitterrost / Industriestahl (Laufsteg, Rohrbruecke, Treppen, Traeger).
        if (abs(normale.y) > 0.6)
        {
            vec2 g = abs(fract(p*11.0) - 0.5);
            float steg = 1.0 - smoothstep(0.30, 0.42, max(g.x, g.y));
            float korn = fbm(p*3.0);
            grundfarbe *= mix(0.45 + 0.55*steg, 0.82, 1.0 - fein)*(0.88 + 0.22*korn);
        }
        else
        {
            float korn = fbm(p*2.8 + vec2(6.0, 2.0));
            grundfarbe *= 0.86 + 0.24*korn;
        }
        glanzStaerke = 0.36;
        glanzExp = 34.0;
    }
    else if (art < 16.5)
    {
        // 16: Holzkisten & Paletten (horizontale Bretter, Maserung).
        vec2 lp = musterFlaeche();
        float brett = floor(lp.y/0.19);
        float inBrett = fract(lp.y/0.19);
        float fuge = smoothstep(0.02, 0.07, min(inBrett, 1.0 - inBrett));
        float maser = fbm(vec2(lp.x*2.2, lp.y*16.0) + vec2(brett*3.7, 1.2));
        float ton = 0.88 + 0.22*hash12(vec2(brett, 4.1));
        vec3 f = grundfarbe*ton*(0.84 + 0.28*maser*mittel)*mix(0.62, 1.0, mix(1.0, fuge, mittel));
        grundfarbe = f;
        glanzStaerke = 0.05;
        glanzExp = 16.0;
    }
    else
    {
        // 17: Rostiges Metall (Tanks, Rohre, alte Stahlteile) - feine Patina statt grosser Flecken.
        float fleck = fbm(p*2.1 + vec2(2.3, 6.7));
        float detail = rauschen(p*7.5);
        float rostAnteil = smoothstep(0.55, 0.80, fleck*0.72 + detail*0.28);
        vec3 rost = vec3(0.24, 0.085, 0.030)*(0.78 + 0.44*detail);
        vec3 metall = grundfarbe*(0.88 + 0.20*fbm(p*2.8));
        grundfarbe = mix(metall, rost, rostAnteil*0.46);
        glanzStaerke = mix(0.32, 0.05, rostAnteil);
        glanzExp = 32.0;
    }
}

// --- Prozedurale Waffen-Oberflaechen (Stahl, Polymer, Blankstahl) -------------------------
void wendeWaffenOberflaecheAn(float art, inout vec3 grundfarbe, vec3 normale,
                              out float glanzStaerke, out float glanzExp, out float metallSpiegel)
{
    vec2 p = musterFlaeche();
    if (art < 18.5)
    {
        // 18: Waffenstahl (gebuerstet/brueniert, dezenter Schliff laengs der Waffe, klare Lichtkanten).
        float schliff = rauschen(vec2(p.x*190.0, p.y*26.0));
        float patina = fbm(p*28.0 + vec2(3.7, 5.1));
        grundfarbe *= (0.91 + 0.13*schliff)*(0.94 + 0.12*patina);
        glanzStaerke = 0.55;
        glanzExp = 44.0;
        metallSpiegel = 0.24;
    }
    else if (art < 19.5)
    {
        // 19: Taktik-Polymer / Griffstruktur (feine Matte-Koernung, weicher Seidenglanz).
        float stipple = rauschen(p*260.0 + vec2(1.3, 2.7));
        float mikro = fbm(p*75.0 + vec2(8.1, 4.2));
        grundfarbe *= (0.92 + 0.12*stipple)*(0.95 + 0.10*mikro);
        glanzStaerke = 0.17;
        glanzExp = 18.0;
        metallSpiegel = 0.05;
    }
    else
    {
        // 20: Blanker Maschinenstahl (Verschluss, Patronenlager, Stifte, Schrauben).
        float schliff = rauschen(vec2(p.x*250.0, p.y*38.0));
        grundfarbe *= 0.90 + 0.18*schliff;
        glanzStaerke = 1.05;
        glanzExp = 64.0;
        metallSpiegel = 0.55;
    }
}

// --- Erweiterte Waffen-Skins (21..51): Hilfsfunktionen -----------------------------------
vec2 hash22(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx)*vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz)*p3.zy);
}

mat2 dreh2(float w)
{
    float c = cos(w);
    float s = sin(w);
    return mat2(c, -s, s, c);
}

// Waffen-UV in Metern: x laeuft auf Seiten- und Ober-/Unterflaechen immer entlang des Laufs (+z).
vec2 waffenUv()
{
    vec3 n = abs(fragLokalNormale);
    if (n.x > n.y && n.x > n.z) return vec2(fragLokal.z, fragLokal.y);
    if (n.y > n.z) return vec2(fragLokal.z, fragLokal.x);
    return fragLokal.xy;
}

void baueBasis(vec3 n, out vec3 t1, out vec3 t2)
{
    vec3 hilf = abs(n.y) < 0.92 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    t1 = normalize(cross(hilf, n));
    t2 = cross(n, t1);
}

// Exakter Voronoi-Abstand: x = Abstand zum Zentrum, y = Abstand zur Zellgrenze, z = Zell-Hash 0..1.
vec3 voronoiZelle(vec2 p, float unruhe)
{
    vec2 n = floor(p);
    vec2 f = fract(p);
    vec2 mb = vec2(0.0);
    vec2 mr = vec2(0.0);
    float md = 8.0;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 o = 0.5 + (hash22(n + g) - 0.5)*unruhe;
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md)
            {
                md = d;
                mr = r;
                mb = g;
            }
        }
    }
    float kante = 8.0;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            if (dot(mb - g, mb - g) < 0.001) continue;
            vec2 o = 0.5 + (hash22(n + g) - 0.5)*unruhe;
            vec2 r = g + o - f;
            vec2 diff = r - mr;
            float dl = length(diff);
            if (dl > 1.0e-4)
            {
                kante = min(kante, dot(0.5*(mr + r), diff/dl));
            }
        }
    }
    return vec3(sqrt(max(md, 0.0)), kante, hash12(n + mb));
}

// Animierter Voronoi fuer blubbernde Biohazard-Zellen.
vec3 voronoiAnim(vec2 p, float zeit)
{
    vec2 n = floor(p);
    vec2 f = fract(p);
    vec2 mb = vec2(0.0);
    vec2 mr = vec2(0.0);
    float md = 8.0;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 h = hash22(n + g);
            vec2 o = 0.5 + 0.38*sin(zeit*1.65 + 6.2832*h);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md)
            {
                md = d;
                mr = r;
                mb = g;
            }
        }
    }
    float kante = 8.0;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            if (dot(mb - g, mb - g) < 0.001) continue;
            vec2 h = hash22(n + g);
            vec2 o = 0.5 + 0.38*sin(zeit*1.65 + 6.2832*h);
            vec2 r = g + o - f;
            vec2 diff = r - mr;
            float dl = length(diff);
            if (dl > 1.0e-4) kante = min(kante, dot(0.5*(mr + r), diff/dl));
        }
    }
    return vec3(sqrt(max(md, 0.0)), kante, hash12(n + mb));
}

// Sauberes Sechseck-Gitter: x = Randabstand (0 an Fuge, 0.5 Mitte), y = Zell-Hash, zw = lokaler Versatz.
vec4 wabenGitter(vec2 p)
{
    const vec2 r = vec2(1.0, 1.7320508);
    const vec2 h = r*0.5;
    vec2 a = mod(p, r) - h;
    vec2 b = mod(p - h, r) - h;
    vec2 gv = (dot(a, a) < dot(b, b)) ? a : b;
    vec2 id = p - gv;
    vec2 ap = abs(gv);
    float hexDist = max(dot(ap, normalize(r)), ap.x);
    return vec4(0.5 - hexDist, hash12(floor(id*10.0 + 0.5)), gv.x, gv.y);
}

// Sternenschicht fuer den Parallax-Galaxie-Skin.
vec3 sternEbene(vec2 uv, float skal, float schwelle, float zeit)
{
    vec2 g = uv*skal;
    vec2 id = floor(g);
    vec2 f = fract(g) - 0.5;
    vec3 h = hash32(id);
    if (h.x < schwelle) return vec3(0.0);
    vec2 pos = (h.yz - 0.5)*0.64;
    float d = length(f - pos);
    float kern = exp(-d*d*260.0);
    float kreuz = exp(-abs(f.x - pos.x)*55.0)*exp(-abs(f.y - pos.y)*14.0)
                + exp(-abs(f.y - pos.y)*55.0)*exp(-abs(f.x - pos.x)*14.0);
    float funkeln = 0.58 + 0.42*sin(zeit*(2.2 + 3.8*h.y) + h.z*62.83);
    vec3 ton = mix(vec3(0.65, 0.82, 1.0), vec3(1.0, 0.88, 0.72), h.z);
    ton = mix(ton, vec3(1.0, 0.65, 0.95), smoothstep(0.75, 0.98, h.y)*0.55);
    return ton*(kern*1.65 + kreuz*0.28)*funkeln;
}

// Leoparden-Rosetten im Waffenraum: x = Kern-Maske (farbiges Zentrum), y = dunkler offener Ring + Fuellflecken.
vec2 leopardMuster(vec2 uv, float zellGroesse, float weichheit, float warpStaerke)
{
    vec2 p = uv/zellGroesse;
    // Organische Verzerrung, damit keine Rosette wie ein geometrischer Kreis wirkt.
    vec2 warp = vec2(fbm(p*1.65 + vec2(1.7, 4.3)), fbm(p*1.65 + vec2(8.2, 2.9))) - 0.5;
    vec2 pw = p + warp*warpStaerke;

    // Primaeres Voronoi-Gitter mit lokalem Vektor zum Zellzentrum (fuer C-foermige, aufgebrochene Rosetten).
    vec2 n = floor(pw);
    vec2 f = fract(pw);
    vec2 bestRel = vec2(0.0);
    vec2 bestId = vec2(0.0);
    float md = 8.0;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 id = n + g;
            vec2 o = 0.5 + (hash22(id) - 0.5)*0.76;
            vec2 rel = f - (g + o);
            float d = dot(rel, rel);
            if (d < md)
            {
                md = d;
                bestRel = rel;
                bestId = id;
            }
        }
    }

    vec3 h = hash32(bestId + vec2(3.1, 7.7));
    float h4 = hash12(bestId*1.37 + vec2(19.4, 5.2));
    // Jede Rosette leicht zufaellig gedreht und organisch gestreckt (Oval/Bohnenform).
    vec2 lokal = dreh2(h.x*6.2832)*bestRel;
    lokal.y *= 1.18 + 0.38*h.y;
    // Zusaetzliche kleine lokale Beulen fuer natuerliche Kontur.
    float theta = atan(lokal.y, lokal.x);
    float r = length(lokal) + 0.055*sin(theta*3.0 + h.z*6.2832) + 0.032*cos(theta*5.0 - h4*6.2832);
    float zellSkal = 0.94 + 0.30*h4;
    float rn = r/zellSkal;

    float kernMaske = 0.0;
    float ringMaske = 0.0;
    float aa = max(weichheit, 0.014);

    if (h.z > 0.22)
    {
        // Rosette: farbiges Zentrum, umgeben von 2 oder 3 kraeftigen, aufgebrochenen dunklen C-Boegen.
        float boegen = (h.y > 0.42) ? 3.0 : 2.0;
        float winkelPhase = theta*boegen + h.x*6.2832 + 0.55*sin(theta*2.0 + h4*6.2832);
        float bogenForm = sin(winkelPhase) + 0.28*cos(theta*(boegen + 1.0) - h.z*6.2832);
        // Dicke schwillt in der Bogenmitte an und rundet an den Luecken sauber auf 0 ab.
        float dicke = (0.118 + 0.026*h4)*smoothstep(-0.38, 0.30, bogenForm);
        float ringMitte = 0.295 + 0.028*sin(theta*2.0 + h.z*6.2832);
        float ringDist = abs(rn - ringMitte) - dicke;
        ringMaske = 1.0 - smoothstep(-aa, aa, ringDist);

        // Leicht versetztes, organisches Zentrum innerhalb der Rosette.
        vec2 kernVersatz = (hash22(bestId + vec2(11.3, 2.7)) - 0.5)*0.075;
        float rKern = length(lokal - kernVersatz)/zellSkal + 0.035*sin(theta*3.0 + h4*6.2832);
        kernMaske = 1.0 - smoothstep(0.275 - aa, 0.275 + aa, rKern);
    }
    else
    {
        // Kleiner kompakter dunkler Fuellfleck zwischen den Rosetten.
        float fleckR = 0.175 + 0.055*h4;
        ringMaske = 1.0 - smoothstep(fleckR - aa, fleckR + aa, rn);
    }

    // Zweite feinere Schicht kleiner dunkler Fuellpunkte in den offenen Luecken zwischen Rosetten.
    vec2 p2 = (uv + vec2(0.013, 0.021))/(zellGroesse*0.84);
    vec2 pw2 = p2 + warp*(warpStaerke*0.75);
    vec2 n2 = floor(pw2);
    vec2 f2 = fract(pw2);
    float d2 = 8.0;
    vec2 id2 = vec2(0.0);
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            vec2 g = vec2(float(i), float(j));
            vec2 cid = n2 + g;
            vec2 o = 0.5 + (hash22(cid + vec2(17.1, 9.3)) - 0.5)*0.82;
            vec2 rel = f2 - (g + o);
            float dd = dot(rel, rel);
            if (dd < d2)
            {
                d2 = dd;
                id2 = cid;
            }
        }
    }
    float hSub = hash12(id2 + vec2(41.2, 13.7));
    float subR = 0.14 + 0.055*hSub;
    float inLuecke = smoothstep(0.39, 0.48, rn);
    float subFleck = (1.0 - smoothstep(subR - aa, subR + aa, sqrt(d2)))*step(0.42, hSub)*inLuecke;
    ringMaske = max(ringMaske, subFleck);

    return vec2(kernMaske, ringMaske);
}

// --- Taktik- (21..26) & Design-Skins (27..32, 52..53): Oberflaeche vor Standard-Beleuchtung ---
void wendeTaktikDesignSkinAn(float art, inout vec3 grundfarbe, inout vec3 normale,
                             out float glanzStaerke, out float glanzExp, out float metallSpiegel)
{
    vec2 uv = waffenUv();
    vec3 t1, t2;
    baueBasis(normale, t1, t2);
    glanzStaerke = 0.16;
    glanzExp = 24.0;
    metallSpiegel = 0.06;

    if (art < 21.5)
    {
        // 21: Arktis - scharfkantige Winter-Splitter in Weiss, Eisgrau und kuehlem Hellblau.
        vec3 v1 = voronoiZelle(uv/0.052, 0.92);
        vec3 v2 = voronoiZelle(dreh2(0.68)*uv/0.036 + vec2(4.1, 2.3), 0.95);
        float w = v1.z*0.62 + v2.z*0.38;
        vec3 schnee = vec3(0.72, 0.77, 0.83);
        vec3 eisgrau = vec3(0.30, 0.36, 0.42);
        vec3 hellblau = vec3(0.38, 0.55, 0.72);
        vec3 schiefer = vec3(0.09, 0.13, 0.18);
        vec3 c = schnee;
        if (w < 0.28) c = schiefer;
        else if (w < 0.52) c = eisgrau;
        else if (w < 0.74) c = hellblau;
        // Feine scharfe Bruchkanten zwischen Eissplittern
        float riss = 1.0 - smoothstep(0.0, 0.025, min(v1.y, v2.y));
        c *= 0.93 + 0.10*rauschen(uv*220.0) - 0.08*riss;
        grundfarbe = c;
        glanzStaerke = 0.15;
        glanzExp = 22.0;
        metallSpiegel = 0.05;
    }
    else if (art < 22.5)
    {
        // 22: Carbon - praezises diagonales 2x2-Twill-Carbon-Gewebe mit anisotropem Glanz.
        vec2 cw = uv*275.0;
        vec2 cid = floor(cw);
        vec2 cf = fract(cw);
        float diag = mod(cid.x + cid.y, 4.0);
        bool kett = diag < 2.0;
        float quer = kett ? cf.y : cf.x;
        float laengs = kett ? cf.x : cf.y;
        float bogen = sin(quer*3.14159);
        float schattenFuge = 0.76 + 0.24*sin(laengs*3.14159);
        float dQuer = cos(quer*3.14159);
        // Daempfung bei sehr kleinem Pixel-Fussabdruck gegen Flimmern
        float pixelBreite = max(fwidth(cw.x), fwidth(cw.y));
        float kontrast = 1.0 - smoothstep(0.45, 1.4, pixelBreite);
        vec3 kipp = kett ? (t2*dQuer*0.28 + t1*0.14) : (t1*dQuer*0.28 - t2*0.14);
        normale = normalize(normale + kipp*kontrast);
        float faserHell = mix(0.5, bogen*schattenFuge, kontrast);
        float tonUnterschied = kett ? 1.18 : 0.74;
        grundfarbe = mix(vec3(0.015, 0.017, 0.021), vec3(0.082, 0.090, 0.104)*tonUnterschied, faserHell);
        glanzStaerke = 0.78;
        glanzExp = 58.0;
        metallSpiegel = 0.36;
    }
    else if (art < 23.5)
    {
        // 23: Splitter - grosse scharfe geometrische Dreiecks-/Bruch-Flaechen (M90 / Low-Poly).
        vec2 q = uv/0.064;
        vec2 schraeg = mat2(1.0, 0.56, 0.0, 1.12)*q;
        vec2 z = floor(schraeg);
        vec2 f = fract(schraeg);
        float halb = step(f.x, f.y);
        vec2 dreieckId = z*2.0 + vec2(halb, 1.0 - halb);
        // Gruppierung ueber zweite verschobene Schnittlinie fuer groessere unregelmaessige Splitter
        float schnitt = step(0.45, fract(dot(uv, vec2(7.5, -11.2))));
        float h = hash12(dreieckId + vec2(schnitt*3.7, schnitt*1.9));
        vec3 anthrazit = vec3(0.042, 0.048, 0.058);
        vec3 beton = vec3(0.24, 0.26, 0.28);
        vec3 nachtblau = vec3(0.045, 0.105, 0.21);
        vec3 hellgrau = vec3(0.44, 0.47, 0.50);
        vec3 c = beton;
        if (h < 0.30) c = anthrazit;
        else if (h < 0.60) c = nachtblau;
        else if (h > 0.84) c = hellgrau;
        grundfarbe = c*(0.94 + 0.10*rauschen(uv*190.0));
        glanzStaerke = 0.18;
        glanzExp = 24.0;
        metallSpiegel = 0.08;
    }
    else if (art < 24.5)
    {
        // 24: Wabe - sauberes Sechseck-Gitter mit dunklen Fugen in Sand, Ocker und Dunkelbraun.
        vec4 w = wabenGitter(uv/0.0175);
        float zellFbm = fbm(floor(uv/0.0175)*0.18 + vec2(2.3, 5.7));
        float mixWert = clamp(zellFbm*0.72 + w.y*0.28, 0.0, 1.0);
        vec3 braun = vec3(0.095, 0.065, 0.038);
        vec3 ocker = vec3(0.32, 0.22, 0.10);
        vec3 sand = vec3(0.50, 0.40, 0.23);
        vec3 c = mix(braun, ocker, smoothstep(0.22, 0.55, mixWert));
        c = mix(c, sand, smoothstep(0.55, 0.84, mixWert));
        float fuge = smoothstep(0.032, 0.078, w.x);
        float kanteGlanz = smoothstep(0.07, 0.13, w.x)*(1.0 - smoothstep(0.13, 0.22, w.x));
        c = mix(vec3(0.025, 0.020, 0.015), c*(0.95 + 0.12*kanteGlanz), fuge);
        normale = normalize(normale + (t1*w.z + t2*w.w)*(1.0 - fuge)*0.32);
        grundfarbe = c*(0.94 + 0.10*rauschen(uv*200.0));
        glanzStaerke = mix(0.08, 0.24, fuge);
        glanzExp = 26.0;
        metallSpiegel = 0.09;
    }
    else if (art < 25.5)
    {
        // 25: BlutTiger - tiefes Mattschwarz mit scharfen, geschwungenen dunkel-/karmesinroten Streifen.
        vec2 q = uv/0.034;
        float bieg = 1.75*fbm(q*0.62 + vec2(1.9, 4.3));
        float muster1 = sin((q.x*1.12 + q.y*0.58 + bieg)*3.14159);
        float muster2 = sin((q.x*1.65 - q.y*0.42 + 1.4*fbm(q*0.85 + vec2(9.1, 2.2)))*3.14159);
        float streifen = max(smoothstep(0.26, 0.36, muster1), smoothstep(0.58, 0.68, muster2)*0.85);
        float kern = smoothstep(0.45, 0.88, muster1);
        vec3 schwarz = vec3(0.016, 0.015, 0.018)*(0.92 + 0.14*rauschen(uv*240.0));
        vec3 karmesin = mix(vec3(0.24, 0.012, 0.016), vec3(0.62, 0.024, 0.028), kern);
        grundfarbe = mix(schwarz, karmesin, streifen);
        glanzStaerke = mix(0.14, 0.36, streifen);
        glanzExp = 34.0;
        metallSpiegel = mix(0.06, 0.14, streifen);
    }
    else if (art < 26.5)
    {
        // 26: Warnung - schraege gelb-schwarze Industrie-Warnstreifen mit Lack-Abplatzungen und Stahl-Kratzern.
        float band = fract((uv.x + uv.y)/0.048);
        float streifen = smoothstep(0.48, 0.51, band)*(1.0 - smoothstep(0.97, 1.0, band));
        vec3 gelb = vec3(0.76, 0.47, 0.018);
        vec3 dunkel = vec3(0.022, 0.024, 0.028);
        vec3 lack = mix(dunkel, gelb, streifen);
        // Realistische Lack-Abplatzungen und Metallkratzer
        float schadenFeld = fbm(uv*26.0 + vec2(3.1, 7.8));
        float kantenKratzer = rauschen(vec2(uv.x*110.0, uv.y*16.0) + vec2(2.4, 5.1));
        float abplatz = smoothstep(0.61, 0.67, schadenFeld*0.78 + kantenKratzer*0.30);
        float feinKratzer = smoothstep(0.79, 0.85, rauschen(vec2(uv.x*185.0, uv.y*24.0)));
        float blank = clamp(abplatz + feinKratzer*0.55, 0.0, 1.0);
        float dreck = 0.82 + 0.24*fbm(uv*19.0 + vec2(8.0, 1.5));
        vec3 stahl = vec3(0.26, 0.28, 0.31)*(0.88 + 0.20*rauschen(vec2(uv.x*220.0, uv.y*30.0)));
        grundfarbe = mix(lack*dreck, stahl, blank);
        glanzStaerke = mix(0.20, 0.82, blank);
        glanzExp = mix(24.0, 56.0, blank);
        metallSpiegel = mix(0.08, 0.52, blank);
    }
    else if (art < 27.5)
    {
        // 27: Topografie - tiefes Anthrazit mit feinen geschwungenen Hoehenlinien in Mattgold & Hellgrau.
        float h = fbm(uv*11.0 + vec2(3.4, 7.1)) + 0.34*fbm(uv*22.5 + vec2(1.2, 5.8));
        float stufe = h*11.5;
        float abstand = abs(fract(stufe) - 0.5);
        float fw = clamp(fwidth(stufe), 0.012, 0.12);
        float hauptLinie = 1.0 - smoothstep(fw*0.55, fw*1.65, abstand);
        // Jede dritte Hoehenlinie als edle Gold-Leitlinie, dazwischen feines Silber-Hellgrau
        float ringNr = mod(floor(stufe + 0.5), 3.0);
        bool istGold = ringNr < 0.5;
        vec3 basis = vec3(0.022, 0.025, 0.030)*(0.94 + 0.10*rauschen(uv*210.0));
        vec3 goldLinie = vec3(0.74, 0.52, 0.15);
        vec3 grauLinie = vec3(0.30, 0.33, 0.37);
        vec3 linienFarbe = istGold ? goldLinie : grauLinie;
        float linienStaerke = istGold ? hauptLinie : hauptLinie*0.72;
        grundfarbe = mix(basis, linienFarbe, linienStaerke);
        glanzStaerke = mix(0.18, istGold ? 0.82 : 0.40, linienStaerke);
        glanzExp = mix(24.0, 52.0, linienStaerke);
        metallSpiegel = mix(0.08, istGold ? 0.58 : 0.22, linienStaerke);
    }
    else if (art < 28.5)
    {
        // 28: Prototyp - scharfe geometrische Farbbloecke (Weiss, Signal-Orange, Mattschwarz - Sci-Fi Sportwaffe).
        float diag1 = uv.x*0.92 + uv.y*0.62;
        float diag2 = uv.x*0.92 - uv.y*0.55;
        vec3 weiss = vec3(0.76, 0.78, 0.81);
        vec3 orange = vec3(0.86, 0.21, 0.015);
        vec3 schwarz = vec3(0.022, 0.024, 0.029);
        vec3 c = weiss;
        // Grosser schwarzer Diagonalblock hinten + vorderer Keil
        float schwarzBlock = smoothstep(-0.04, -0.036, -diag1 - 0.07)
                           + smoothstep(0.24, 0.244, diag1)*smoothstep(0.32, 0.316, diag1);
        schwarzBlock = clamp(schwarzBlock, 0.0, 1.0);
        c = mix(c, schwarz, schwarzBlock);
        // Knackige Signal-Orange Diagonalstreifen & Technik-Bloecke
        float orangeBlock = smoothstep(0.02, 0.024, diag1)*smoothstep(0.115, 0.111, diag1)
                          + smoothstep(0.155, 0.159, diag1)*smoothstep(0.185, 0.181, diag1)
                          + smoothstep(-0.18, -0.176, diag2)*smoothstep(-0.135, -0.139, diag2)*step(0.005, uv.y);
        orangeBlock = clamp(orangeBlock, 0.0, 1.0);
        c = mix(c, orange, orangeBlock);
        // Feine technische Panel-Linie
        float nut = 1.0 - smoothstep(0.0012, 0.0030, abs(uv.y - 0.015));
        c = mix(c, schwarz, nut*0.80);
        grundfarbe = c*(0.96 + 0.06*rauschen(uv*220.0));
        glanzStaerke = 0.28;
        glanzExp = 36.0;
        metallSpiegel = 0.10;
    }
    else if (art < 29.5)
    {
        // 29: Viper - ueberlappende Reptilien-Schuppen mit Seidenglanz in Smaragd, Dunkelgruen und Schwarz.
        vec2 sc = uv/vec2(0.0135, 0.0115);
        float besteHoehe = -1.0;
        vec2 bestLokal = vec2(0.0);
        float bestId = 0.0;
        for (int reihe = -1; reihe <= 1; reihe++)
        {
            float rx = floor(sc.x) + float(reihe);
            float versatz = mod(rx, 2.0)*0.5;
            float ry = floor(sc.y + versatz);
            vec2 lokal = vec2(sc.x - rx, (sc.y + versatz) - ry) - vec2(0.5, 0.5);
            // Schuppenform: runde Spitze nach hinten (-x), breite Ueberlappung
            vec2 form = vec2(lokal.x*0.82, lokal.y*1.12);
            float d = length(form);
            if (d < 0.62)
            {
                float tiefe = (0.62 - d) + float(reihe)*0.18;
                if (tiefe > besteHoehe)
                {
                    besteHoehe = tiefe;
                    bestLokal = lokal;
                    bestId = hash12(vec2(rx, ry));
                }
            }
        }
        float dK = clamp(length(vec2(bestLokal.x*0.82, bestLokal.y*1.12))/0.62, 0.0, 1.0);
        float randSchatten = 1.0 - smoothstep(0.68, 0.98, dK);
        float grat = exp(-abs(bestLokal.y)*9.0)*0.35;
        vec3 dunkel = vec3(0.008, 0.022, 0.012);
        vec3 smaragd = mix(vec3(0.022, 0.21, 0.072), vec3(0.055, 0.42, 0.13), bestId*0.65 + (1.0 - dK)*0.35);
        vec3 c = mix(dunkel, smaragd*(0.85 + grat), randSchatten);
        normale = normalize(normale + (t1*bestLokal.x + t2*bestLokal.y)*0.42);
        grundfarbe = c;
        glanzStaerke = 0.54;
        glanzExp = 44.0;
        metallSpiegel = 0.22;
    }
    else if (art < 30.5)
    {
        // 30: Marmor - polierter weiss-cremefarbener Stein mit weichen grauen und glaenzenden goldenen Adern.
        vec2 q = uv*7.8;
        vec2 w = vec2(fbm(q + vec2(1.7, 9.2)), fbm(q + vec2(8.3, 2.8)));
        float m = fbm(q + 2.5*w);
        float w2 = fbm(q*1.6 + vec2(m*3.1, -m*2.4));
        vec3 creme = vec3(0.76, 0.74, 0.69);
        vec3 grau = vec3(0.36, 0.38, 0.42);
        vec3 stein = mix(creme, grau, smoothstep(0.38, 0.78, m)*0.65);
        float rille1 = abs(sin((q.x*2.1 + q.y*1.4 + 4.4*m)*1.55));
        float rille2 = abs(sin((q.x*1.3 - q.y*2.4 + 3.8*w2)*1.85));
        float grauAder = (1.0 - smoothstep(0.0, 0.14, rille1))*0.42;
        float goldAder = max(1.0 - smoothstep(0.0, 0.042, rille1), (1.0 - smoothstep(0.0, 0.032, rille2))*0.78);
        goldAder *= smoothstep(0.32, 0.66, w2);
        stein = mix(stein, vec3(0.22, 0.24, 0.27), grauAder);
        vec3 goldTon = vec3(0.80, 0.56, 0.14);
        grundfarbe = mix(stein, goldTon, goldAder);
        glanzStaerke = mix(0.68, 1.05, goldAder);
        glanzExp = 74.0;
        metallSpiegel = mix(0.24, 0.74, goldAder);
    }
    else if (art < 31.5)
    {
        // 31: Endzeit - stark verwitterter Stahl mit Rostflecken, abgeplatzter Farbe, Kratzern und Oel-Patina.
        float rostFeld = fbm(uv*15.5 + vec2(2.1, 6.4));
        float rostDetail = rauschen(uv*68.0 + vec2(5.2, 1.9));
        float rostMaske = smoothstep(0.46, 0.72, rostFeld*0.70 + rostDetail*0.30);
        float lackMaske = smoothstep(0.50, 0.58, fbm(uv*10.5 + vec2(9.4, 3.2)))*(1.0 - rostMaske*0.85);
        float oel = smoothstep(0.58, 0.80, fbm(uv*13.0 + vec2(4.7, 11.2)));
        float kratzer = smoothstep(0.76, 0.84, rauschen(vec2(uv.x*170.0, uv.y*20.0)));
        vec3 stahl = vec3(0.11, 0.12, 0.135)*(0.86 + 0.22*fbm(uv*34.0));
        vec3 altLack = vec3(0.13, 0.16, 0.10)*(0.85 + 0.24*rostDetail);
        vec3 rost = mix(vec3(0.14, 0.032, 0.010), vec3(0.36, 0.095, 0.020), rostDetail);
        vec3 c = mix(stahl, altLack, lackMaske);
        c = mix(c, rost, rostMaske*0.92);
        c = mix(c, vec3(0.018, 0.017, 0.016), oel*0.62);
        c = mix(c, vec3(0.32, 0.34, 0.37), kratzer*0.78);
        normale = normalize(normale + (t1*(rostDetail - 0.5) + t2*(rostFeld - 0.5))*rostMaske*0.24);
        grundfarbe = c;
        glanzStaerke = mix(mix(0.34, 0.04, rostMaske), 0.72, max(kratzer, oel*0.65));
        glanzExp = mix(22.0, 48.0, max(kratzer, oel));
        metallSpiegel = mix(mix(0.22, 0.02, rostMaske), 0.45, kratzer);
    }
    else if (art < 32.5)
    {
        // 32: Splatter - dunkles Gehaeuse mit lebhaften, scharfkantigen Farbspritzern in Cyan, Magenta und Gelb.
        vec3 basis = vec3(0.022, 0.024, 0.030)*(0.92 + 0.12*rauschen(uv*220.0));
        vec2 w1 = vec2(fbm(uv*24.0 + vec2(1.1, 2.3)), fbm(uv*24.0 + vec2(5.4, 7.1))) - 0.5;
        vec3 vCyan = voronoiZelle((uv + w1*0.020)/0.056, 0.96);
        vec3 vMag  = voronoiZelle((uv - w1*0.018 + vec2(0.031, 0.019))/0.052, 0.96);
        vec3 vGelb = voronoiZelle((uv + w1*0.016 + vec2(-0.024, 0.037))/0.060, 0.96);
        float mCyan = (1.0 - smoothstep(0.18, 0.22, vCyan.x))*step(0.56, vCyan.z);
        float mMag  = (1.0 - smoothstep(0.17, 0.21, vMag.x))*step(0.55, vMag.z);
        float mGelb = (1.0 - smoothstep(0.15, 0.19, vGelb.x))*step(0.60, vGelb.z);
        // Feine zusaetzliche Farbtropfen fuer echten Street-Art-Spritzer-Look
        vec3 tCyan = voronoiZelle(uv/0.017 + vec2(3.1, 1.4), 0.98);
        vec3 tMag  = voronoiZelle(uv/0.016 + vec2(8.7, 5.2), 0.98);
        vec3 tGelb = voronoiZelle(uv/0.018 + vec2(2.4, 9.3), 0.98);
        mCyan = max(mCyan, (1.0 - smoothstep(0.11, 0.15, tCyan.x))*step(0.76, tCyan.z));
        mMag  = max(mMag,  (1.0 - smoothstep(0.11, 0.15, tMag.x))*step(0.76, tMag.z));
        mGelb = max(mGelb, (1.0 - smoothstep(0.10, 0.14, tGelb.x))*step(0.78, tGelb.z));
        vec3 c = basis;
        c = mix(c, vec3(0.025, 0.66, 0.88), mCyan);
        c = mix(c, vec3(0.84, 0.045, 0.48), mMag);
        c = mix(c, vec3(0.94, 0.72, 0.025), mGelb);
        float nass = clamp(mCyan + mMag + mGelb, 0.0, 1.0);
        grundfarbe = c;
        glanzStaerke = mix(0.14, 0.58, nass);
        glanzExp = mix(20.0, 52.0, nass);
        metallSpiegel = mix(0.06, 0.16, nass);
    }
    else if (art < 52.5)
    {
        // 52: Leopard - warmes goldbraunes Fell mit dichten, organischen dunklen Rosetten und warmbraunen Kernen.
        vec2 leo = leopardMuster(uv, 0.027, 0.028, 0.44);
        float fellTon = fbm(uv*24.0 + vec2(2.3, 6.1));
        // Feine Fell-Struktur entlang der Waffe fuer natuerlichen Samt-Look
        float haar = 0.90 + 0.16*rauschen(vec2(uv.x*240.0, uv.y*95.0)) + 0.06*(rauschen(uv*340.0) - 0.5);
        vec3 basis = mix(vec3(0.28, 0.145, 0.045), vec3(0.48, 0.275, 0.092), fellTon);
        vec3 kern = mix(vec3(0.110, 0.038, 0.010), vec3(0.185, 0.068, 0.018), fellTon);
        vec3 dunkel = vec3(0.012, 0.007, 0.004);
        vec3 c = mix(basis, kern, leo.x*0.95);
        c = mix(c, dunkel, leo.y);
        grundfarbe = c*haar;
        glanzStaerke = 0.11;
        glanzExp = 18.0;
        metallSpiegel = 0.03;
    }
    else
    {
        // 53: LeopardPink - pastellrosa Basis mit kraeftigen tiefschwarzen Rosetten und knalligen Hot-Pink-Kernen.
        vec2 leo = leopardMuster(uv, 0.032, 0.015, 0.42);
        vec3 pastell = vec3(0.84, 0.41, 0.55);
        vec3 hotPink = vec3(0.86, 0.060, 0.32);
        vec3 schwarz = vec3(0.008, 0.007, 0.010);
        vec3 c = mix(pastell, hotPink, leo.x);
        c = mix(c, schwarz, leo.y);
        // Sauberer, glatter Lack mit feinster Mikro-Struktur
        grundfarbe = c*(0.96 + 0.06*rauschen(uv*220.0));
        glanzStaerke = 0.24;
        glanzExp = 32.0;
        metallSpiegel = 0.07;
    }
}

// --- Metall & Kristall (33..39), Animiert (40..49) und Reaktiv (50..51) ------------------
vec3 berechneSpezialSkin(float art, inout vec3 grundfarbe, inout vec3 normale, vec3 zumLicht, vec3 zumAuge,
                         float schatten, vec3 umgebung, inout float glanzStaerke, inout float glanzExp)
{
    vec2 uv = waffenUv();
    vec3 t1, t2;
    baueBasis(normale, t1, t2);
    float zielDaempf = mix(1.0, 0.50, clamp(skinZielen, 0.0, 1.0));
    float nl = max(dot(normale, zumLicht), 0.0);
    float fresnel = pow(max(1.0 - max(dot(normale, zumAuge), 0.0), 0.0), 3.0);

    // --- Metall & Kristall (33..39) ---
    if (art < 33.5)
    {
        // 33: Chrom - hochglaenzendes spiegelglattes Silber-Chrom mit klarer Horizont-Spiegelung.
        float politur = 0.96 + 0.04*rauschen(vec2(uv.x*220.0, uv.y*45.0));
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.04)/0.14, 2.0));
        float studioLicht = exp(-pow((r.y - 0.58)/0.22, 2.0));
        vec3 spiegel = mix(vec3(0.08, 0.10, 0.13), vec3(0.92, 0.96, 1.0), smoothstep(-0.22, 0.58, r.y))
                     + vec3(1.0, 0.98, 0.96)*(0.85*horizont + 0.45*studioLicht);
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 96.0);
        vec3 silber = vec3(0.86, 0.90, 0.95)*politur;
        grundfarbe = vec3(0.18, 0.19, 0.21);
        glanzStaerke = 1.6;
        glanzExp = 96.0;
        return silber*(0.14*umgebung + 0.22*nl*(1.0 - schatten))
             + silber*spiegel*(0.92 + 0.35*fresnel)
             + vec3(1.0, 0.99, 0.97)*(glanz*3.0*(1.0 - 0.65*schatten));
    }
    if (art < 34.5)
    {
        // 34: Kupfer - fein gebuerstetes Rosegold/Kupfer mit warmem Rotgold-Horizontglanz.
        float buerste = 0.85 + 0.15*rauschen(vec2(uv.x*250.0, uv.y*30.0));
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.05)/0.19, 2.0));
        vec3 spiegel = mix(vec3(0.14, 0.045, 0.025), vec3(1.0, 0.80, 0.64), smoothstep(-0.28, 0.62, r.y))
                     + vec3(1.0, 0.72, 0.50)*0.85*horizont;
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 52.0);
        vec3 kupfer = vec3(0.84, 0.38, 0.24)*buerste;
        grundfarbe = vec3(0.24, 0.11, 0.07);
        glanzStaerke = 1.3;
        glanzExp = 56.0;
        return kupfer*(0.18*umgebung + 0.32*nl*(1.0 - schatten))
             + kupfer*spiegel*(0.95 + 0.55*fresnel)
             + vec3(1.0, 0.76, 0.56)*(glanz*2.6*(1.0 - 0.65*schatten));
    }
    if (art < 35.5)
    {
        // 35: Damast - geschmiedete fliessende Wellen-Baender in Kobaltblau, Rot-Schimmer und Silber.
        vec2 q = uv*17.0;
        float w1 = fbm(q*0.55 + vec2(2.3, 5.1));
        float w2 = fbm(q*0.90 + vec2(w1*2.4, -w1*1.9));
        float phase = (q.x*1.35 + q.y*0.75 + w2*5.4)*3.14159;
        float welle = sin(phase);
        float abl = cos(phase);
        normale = normalize(normale + (t1*0.16 + t2*0.10)*abl);
        vec3 kobalt = vec3(0.05, 0.13, 0.38);
        vec3 rot = vec3(0.36, 0.045, 0.10);
        vec3 silber = vec3(0.70, 0.76, 0.85);
        float silberBand = smoothstep(0.35, 0.75, welle);
        float rotAnteil = smoothstep(0.45, 0.78, w1)*(1.0 - silberBand);
        vec3 metall = mix(mix(kobalt, rot, rotAnteil), silber, silberBand);
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.06)/0.22, 2.0));
        vec3 spiegel = mix(vec3(0.06, 0.08, 0.16), vec3(0.92, 0.95, 1.0), smoothstep(-0.3, 0.65, r.y))
                     + vec3(0.85, 0.90, 1.0)*0.70*horizont;
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 64.0);
        grundfarbe = metall*0.28;
        glanzStaerke = 1.25;
        glanzExp = 64.0;
        return metall*(0.20*umgebung + 0.34*nl*(1.0 - schatten))
             + metall*spiegel*(0.88 + 0.55*fresnel)
             + mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.72, 0.78), rotAnteil)*(glanz*2.4*(1.0 - 0.65*schatten));
    }
    if (art < 36.5)
    {
        // 36: Titan - angelassenes Oelfilm-Metall mit Duennschicht-Interferenz (Blau -> Violett -> Gold -> Kupfer).
        float buerste = 0.90 + 0.10*rauschen(vec2(uv.x*220.0, uv.y*34.0));
        float film = fresnel*1.45 + fbm(uv*9.5 + vec2(1.4, 3.8))*0.50 + fragLokal.z*0.35;
        vec3 iris = 0.5 + 0.5*cos(6.28318*(film + vec3(0.0, 0.33, 0.67)));
        vec3 titanTon = mix(vec3(0.18, 0.22, 0.30), iris*vec3(1.04, 0.90, 1.12), 0.84)*buerste;
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.05)/0.18, 2.0));
        vec3 spiegel = mix(vec3(0.08, 0.07, 0.14), vec3(0.98, 0.96, 1.0), smoothstep(-0.25, 0.65, r.y))
                     + iris*0.75*horizont;
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 68.0);
        grundfarbe = titanTon*0.25;
        glanzStaerke = 1.35;
        glanzExp = 68.0;
        return titanTon*(0.18*umgebung + 0.30*nl*(1.0 - schatten))
             + titanTon*spiegel*(0.95 + 0.60*fresnel)
             + mix(vec3(1.0), iris, 0.55)*(glanz*2.6*(1.0 - 0.65*schatten));
    }
    if (art < 37.5)
    {
        // 37: Obsidian - tiefschwarze scharf geschliffene Vulkanglas-Facetten mit violett-grauen spiegelnden Kanten.
        vec3 v = voronoiZelle(uv/0.018, 0.96);
        vec3 zufall = hash32(vec2(v.z*127.1, v.z*311.7));
        vec3 facette = normalize(normale + (zufall - 0.5)*0.85);
        normale = facette;
        float kante = 1.0 - smoothstep(0.0, 0.085, v.y);
        float fnl = max(dot(facette, zumLicht), 0.0);
        float fFresnel = pow(max(1.0 - max(dot(facette, zumAuge), 0.0), 0.0), 2.6);
        vec3 r = reflect(-zumAuge, facette);
        vec3 spiegel = mix(vec3(0.02, 0.015, 0.04), vec3(0.48, 0.40, 0.65), smoothstep(-0.2, 0.75, r.y));
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(facette, halb), 0.0), 76.0);
        vec3 glas = vec3(0.014, 0.012, 0.024);
        grundfarbe = vec3(0.03, 0.025, 0.045);
        glanzStaerke = 1.45;
        glanzExp = 76.0;
        return glas*(0.40*umgebung + 0.50*fnl*(1.0 - schatten))
             + spiegel*(0.24 + 0.68*fFresnel + 0.42*kante)
             + vec3(0.72, 0.60, 0.96)*(glanz*2.5*(1.0 - 0.55*schatten) + kante*fFresnel*0.35);
    }
    if (art < 38.5)
    {
        // 38: Rubin - geschliffene Edelstein-Facetten mit tiefroter Glut, hellroten Spiegelungen und Funkelpunkten.
        vec2 p = uv/0.011;
        vec2 zelle = floor(p + vec2(0.5*floor(mod(floor(p.y), 2.0)), 0.0));
        vec3 zufall = hash32(zelle);
        vec3 facette = normalize(normale + (zufall - 0.5)*0.82);
        normale = facette;
        float fnl = max(dot(facette, zumLicht), 0.0);
        float glanz = pow(max(dot(reflect(-zumLicht, facette), zumAuge), 0.0), 42.0);
        float funkeln = smoothstep(0.91, 0.992, dot(facette, zumAuge));
        vec3 r = reflect(-zumAuge, facette);
        float tiefe = 0.55 + 0.65*zufall.y;
        vec3 rubinKern = mix(vec3(0.28, 0.010, 0.024), vec3(0.86, 0.06, 0.11), smoothstep(-0.3, 0.7, r.y));
        grundfarbe = vec3(0.22, 0.015, 0.025);
        glanzStaerke = 1.4;
        glanzExp = 54.0;
        return rubinKern*(0.35*umgebung + 0.55*fnl*(1.0 - schatten) + 0.52)*tiefe
             + vec3(1.0, 0.35, 0.42)*(glanz*2.4*(1.0 - 0.55*schatten))
             + vec3(1.4, 0.85, 0.92)*(funkeln*1.05*zielDaempf);
    }
    if (art < 39.5)
    {
        // 39: Smaragd - geschliffene Edelstein-Facetten in sattem Smaragdgruen mit hellgruenem Funkeln.
        vec2 p = uv/0.011;
        vec2 zelle = floor(p + vec2(0.5*floor(mod(floor(p.y), 2.0)), 0.0));
        vec3 zufall = hash32(zelle);
        vec3 facette = normalize(normale + (zufall - 0.5)*0.82);
        normale = facette;
        float fnl = max(dot(facette, zumLicht), 0.0);
        float glanz = pow(max(dot(reflect(-zumLicht, facette), zumAuge), 0.0), 42.0);
        float funkeln = smoothstep(0.91, 0.992, dot(facette, zumAuge));
        vec3 r = reflect(-zumAuge, facette);
        float tiefe = 0.55 + 0.65*zufall.y;
        vec3 smaragdKern = mix(vec3(0.010, 0.24, 0.075), vec3(0.06, 0.82, 0.32), smoothstep(-0.3, 0.7, r.y));
        grundfarbe = vec3(0.015, 0.20, 0.07);
        glanzStaerke = 1.4;
        glanzExp = 54.0;
        return smaragdKern*(0.35*umgebung + 0.55*fnl*(1.0 - schatten) + 0.52)*tiefe
             + vec3(0.35, 1.0, 0.62)*(glanz*2.4*(1.0 - 0.55*schatten))
             + vec3(0.82, 1.4, 1.05)*(funkeln*1.05*zielDaempf);
    }

    // --- Animierte Skins (40..49) ---
    if (art < 40.5)
    {
        // 40: Magma - zerklueftete Basalt-Platten mit fliessender, pulsierender Glueh-Lava in den Rissen.
        vec2 warp = vec2(fbm(uv*15.0 + vec2(1.4, 3.8)), fbm(uv*15.0 + vec2(6.2, 2.1))) - 0.5;
        vec3 v = voronoiZelle((uv + warp*0.014)/0.032, 0.94);
        float riss = 1.0 - smoothstep(0.02, 0.15, v.y);
        float kern = 1.0 - smoothstep(0.0, 0.055, v.y);
        float fluss = fbm(uv*18.0 - vec2(skinZeit*0.42, skinZeit*0.24));
        float puls = 0.78 + 0.28*sin(skinZeit*2.2 + v.z*6.2832 + fluss*3.0);
        float glut = clamp((riss*(0.65 + 0.55*fluss) + kern*0.55)*puls, 0.0, 1.35);
        vec3 basalt = vec3(0.024, 0.022, 0.025)*(0.80 + 0.36*fbm(uv*42.0));
        vec3 basaltLit = basalt*(umgebung + lichtFarbe*nl*(1.0 - schatten));
        vec3 lava = mix(vec3(0.95, 0.07, 0.01), vec3(1.65, 0.44, 0.02), clamp(glut, 0.0, 1.0));
        lava = mix(lava, vec3(2.25, 1.45, 0.24), smoothstep(0.75, 1.25, glut));
        grundfarbe = basalt*(1.0 - riss*0.7);
        glanzStaerke = 0.18*(1.0 - riss);
        glanzExp = 24.0;
        return basaltLit*(1.0 - riss*0.85) + lava*(riss*1.10*zielDaempf);
    }
    if (art < 41.5)
    {
        // 41: Plasma - fliessende, mehrschichtige Nordlicht-/Energie-Wellen in Cyan und Violett.
        vec2 q = uv*11.0;
        float t = skinZeit*0.85;
        float w1 = fbm(q + vec2(-t*0.7, t*0.35));
        float w2 = fbm(q*1.35 + vec2(w1*2.2 + t*0.5, -t*0.45));
        float band1 = pow(max(0.0, 0.5 + 0.5*sin(q.x*1.6 + q.y*1.2 + w1*5.2 - t*2.4)), 3.0);
        float band2 = pow(max(0.0, 0.5 + 0.5*sin(q.x*1.2 - q.y*1.8 + w2*4.8 + t*1.9)), 3.0);
        float kamm = smoothstep(0.62, 0.96, band1*0.6 + band2*0.6);
        vec3 metall = vec3(0.024, 0.028, 0.050);
        vec3 basisLit = metall*(umgebung + lichtFarbe*nl*(1.0 - schatten))
                      + vec3(0.08, 0.14, 0.26)*(0.35*fresnel);
        vec3 emit = vec3(0.05, 1.30, 1.85)*band1*0.95
                  + vec3(1.18, 0.14, 1.75)*band2*0.95
                  + vec3(1.55, 1.95, 2.25)*kamm*0.65;
        grundfarbe = metall;
        glanzStaerke = 0.65;
        glanzExp = 52.0;
        return basisLit + emit*zielDaempf;
    }
    if (art < 42.5)
    {
        // 42: Platine - mattschwarz mit rechtwinkligen Leiterbahnen; Tuerkis-Impulse wandern entlang +fragLokal.z!
        vec2 g = uv/0.015;
        vec2 id = floor(g);
        vec2 f = fract(g);
        float h = hash12(id);
        // Scharfe Leiterbahnen: Hauptbus entlang x (+z der Waffe), Querabzweigungen und Loet-Knoten
        float bahnH = 1.0 - smoothstep(0.06, 0.11, abs(f.y - 0.5));
        float bahnV = (1.0 - smoothstep(0.06, 0.11, abs(f.x - 0.5)))*step(0.42, h);
        float abzweig = (1.0 - smoothstep(0.04, 0.09, abs((f.x - 0.5) - (f.y - 0.5))))*step(0.72, h);
        float knoten = (1.0 - smoothstep(0.16, 0.23, length(f - 0.5)))*step(0.55, hash12(id + vec2(4.3, 1.9)));
        float bahn = clamp(max(max(bahnH, bahnV), max(abzweig, knoten)), 0.0, 1.0);
        // Lichtimpulse wandern sichtbar von hinten nach vorn entlang fragLokal.z
        float spurOffset = hash12(vec2(id.y, 7.1))*6.2832;
        float welle1 = pow(max(0.0, sin(fragLokal.z*16.0 - skinZeit*4.4 + spurOffset)), 10.0);
        float welle2 = pow(max(0.0, sin(fragLokal.z*10.5 - skinZeit*2.9 + 1.8)), 12.0);
        float knotenBlitz = knoten*(0.35 + 0.95*welle1);
        float impuls = clamp(bahn*(0.16 + 1.15*welle1 + 0.75*welle2) + knotenBlitz*0.55, 0.0, 1.6);
        vec3 platine = vec3(0.015, 0.022, 0.026)*(0.92 + 0.12*rauschen(uv*200.0));
        vec3 kupferSpur = vec3(0.025, 0.16, 0.18);
        vec3 basisLit = mix(platine, kupferSpur, bahn)*(umgebung + lichtFarbe*nl*(1.0 - schatten));
        vec3 tuerkis = mix(vec3(0.04, 1.45, 1.50), vec3(0.85, 2.20, 2.15), smoothstep(0.7, 1.4, impuls));
        grundfarbe = platine;
        glanzStaerke = mix(0.18, 0.65, bahn);
        glanzExp = 44.0;
        return basisLit + tuerkis*(impuls*bahn*zielDaempf);
    }
    if (art < 43.5)
    {
        // 43: Blitz - dunkelblauer Metallgrund mit scharfen, verzweigten, zuckenden Stromboegen.
        float schritt1 = floor(skinZeit*7.5);
        float schritt2 = floor(skinZeit*11.0 + 3.7);
        float zuck1 = 0.74 + 0.32*sin(skinZeit*13.0 + 0.8);
        float zuck2 = 0.55 + 0.55*pow(max(0.0, sin(skinZeit*5.3 + fragLokal.z*4.5)), 2.0);
        float pfad1 = uv.y - 0.008 + 0.052*(fbm(vec2(uv.x*22.0 - skinZeit*2.8, schritt1*1.73)) - 0.5);
        float pfad2 = (uv.y + 0.018)*0.82 - uv.x*0.18 + 0.045*(fbm(vec2(uv.x*30.0 + skinZeit*3.4, schritt2*2.31)) - 0.5);
        float ast = abs(pfad1)*1.0;
        float ast2 = abs(pfad2)*1.0;
        float kern1 = exp(-ast*240.0)*zuck1;
        float hof1  = exp(-ast*38.0)*zuck1;
        float kern2 = exp(-ast2*220.0)*zuck2;
        float hof2  = exp(-ast2*36.0)*zuck2;
        vec3 metall = vec3(0.016, 0.036, 0.095);
        vec3 r = reflect(-zumAuge, normale);
        vec3 spiegel = mix(vec3(0.02, 0.05, 0.14), vec3(0.28, 0.52, 0.90), smoothstep(-0.3, 0.7, r.y));
        vec3 basisLit = metall*(umgebung + lichtFarbe*nl*(1.0 - schatten)) + spiegel*(0.24 + 0.45*fresnel);
        vec3 strom = vec3(0.14, 0.58, 1.75)*(hof1 + hof2*0.85)*0.65
                   + vec3(1.60, 2.15, 2.65)*(kern1 + kern2*0.85);
        grundfarbe = metall;
        glanzStaerke = 0.72;
        glanzExp = 54.0;
        return basisLit + strom*zielDaempf;
    }
    if (art < 44.5)
    {
        // 44: Datenstrom - dunkles Gehaeuse mit rasterartigen gruenen Daten-Spuren und rieselnden hellen Koepfen.
        vec2 dg = uv/vec2(0.0085, 0.0070);
        vec2 zelle = floor(dg);
        vec2 lf = fract(dg);
        // Raster-Spalten entlang der Waffe (jede Spalte eigene Geschwindigkeit & Phase)
        float spalte = zelle.y;
        float tempo = 1.6 + 2.4*hash12(vec2(spalte, 3.1));
        float start = hash12(vec2(spalte, 9.4));
        float spur = fract(dg.x*0.085 - skinZeit*tempo*0.26 + start);
        float schweif = pow(spur, 3.6);
        float kopf = smoothstep(0.91, 0.995, spur);
        // Feine digitale Bit-Zeichen in jeder Zelle
        float zeichenTakt = floor(skinZeit*6.5 + hash12(zelle)*12.0);
        float bitAn = step(0.28, hash12(vec2(zelle.x + zeichenTakt*0.13, zelle.y*1.7)));
        float rahmen = step(0.14, lf.x)*step(lf.x, 0.86)*step(0.16, lf.y)*step(lf.y, 0.84);
        float zeichen = bitAn*rahmen;
        vec3 basis = vec3(0.012, 0.020, 0.015);
        vec3 basisLit = basis*(umgebung + lichtFarbe*nl*(1.0 - schatten));
        vec3 gruen = vec3(0.04, 1.05, 0.28)*schweif*(0.30 + 0.85*zeichen)
                   + vec3(0.85, 2.25, 1.15)*kopf*(0.45 + 0.75*rahmen);
        grundfarbe = basis;
        glanzStaerke = 0.35;
        glanzExp = 36.0;
        return basisLit + gruen*zielDaempf;
    }
    if (art < 45.5)
    {
        // 45: Galaxie - tiefes Weltraum-Schwarzblau mit driftenden Nebeln & Parallax-Sternen im Waffenraum!
        vec3 blickLokal = (waffenMusterAn > 0.5) ? normalize(mat3(waffenInvers)*zumAuge) : zumAuge;
        vec3 an = abs(fragLokalNormale);
        vec2 par = (an.x > an.y && an.x > an.z) ? vec2(blickLokal.z, blickLokal.y)
                 : ((an.y > an.z) ? vec2(blickLokal.z, blickLokal.x) : blickLokal.xy);
        vec2 nebUv = uv - par*0.055 + vec2(skinZeit*0.011, -skinZeit*0.006);
        vec2 q = nebUv*9.0;
        float w1 = fbm(q + vec2(2.1, 5.4));
        float w2 = fbm(q*1.5 + vec2(w1*2.1, -w1*1.7));
        vec3 all = vec3(0.004, 0.006, 0.020);
        vec3 nebel = vec3(0.06, 0.18, 0.72)*smoothstep(0.28, 0.76, w1)
                   + vec3(0.55, 0.07, 0.92)*smoothstep(0.36, 0.82, w2)
                   + vec3(1.05, 0.14, 0.64)*smoothstep(0.54, 0.88, w1*w2*1.9)
                   + vec3(0.12, 0.75, 1.05)*smoothstep(0.62, 0.90, fbm(q*2.2 + 4.0))*0.45;
        vec3 sterneNah  = sternEbene(uv - par*0.028 + vec2(skinZeit*0.004, 0.0), 62.0, 0.74, skinZeit);
        vec3 sterneTief = sternEbene(uv - par*0.072 - vec2(0.0, skinZeit*0.003), 95.0, 0.68, skinZeit*1.3 + 5.0);
        vec3 kosmos = all + (nebel*0.82 + sterneNah*1.15 + sterneTief*0.75)*zielDaempf;
        // Edler dunkler Klarlack-Glanz ueber dem Fenster ins All
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 84.0);
        vec3 rand = mix(vec3(0.14, 0.20, 0.55), vec3(0.55, 0.18, 0.75), fresnel)*fresnel*0.55;
        grundfarbe = vec3(0.02, 0.02, 0.04);
        glanzStaerke = 0.95;
        glanzExp = 84.0;
        return kosmos + rand + vec3(0.85, 0.90, 1.0)*(glanz*1.5*(1.0 - 0.6*schatten));
    }
    if (art < 46.5)
    {
        // 46: Quecksilber - spiegelndes Chrom-Metall mit animierten, sich kreuzenden Fluessigkeitswellen.
        vec2 q = uv*27.0;
        float t = skinZeit*2.2;
        float p1 = q.x*1.15 + q.y*0.65 + t;
        float p2 = -q.x*0.85 + q.y*1.35 - t*1.18;
        float p3 = q.x*1.95 - q.y*1.45 + t*1.60;
        vec2 grad = vec2(cos(p1)*1.15 - cos(p2)*0.85 + cos(p3)*0.95,
                         cos(p1)*0.65 + cos(p2)*1.35 - cos(p3)*0.72);
        normale = normalize(normale + (t1*grad.x + t2*grad.y)*0.22);
        vec3 r = reflect(-zumAuge, normale);
        float horizont = exp(-pow((r.y - 0.05)/0.14, 2.0));
        float studio = exp(-pow((r.y - 0.55)/0.20, 2.0));
        vec3 spiegel = mix(vec3(0.07, 0.10, 0.14), vec3(0.95, 0.98, 1.0), smoothstep(-0.22, 0.55, r.y))
                     + vec3(0.94, 0.98, 1.0)*(0.95*horizont + 0.50*studio);
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 92.0);
        float qFresnel = pow(max(1.0 - max(dot(normale, zumAuge), 0.0), 0.0), 2.5);
        vec3 metall = vec3(0.88, 0.92, 0.98);
        grundfarbe = vec3(0.16, 0.18, 0.21);
        glanzStaerke = 1.65;
        glanzExp = 92.0;
        return metall*(0.12*umgebung + 0.18*max(dot(normale, zumLicht), 0.0)*(1.0 - schatten))
             + metall*spiegel*(0.96 + 0.35*qFresnel)
             + vec3(1.0)*(glanz*3.2*(1.0 - 0.6*schatten));
    }
    if (art < 47.5)
    {
        // 47: Biohazard - dunkles Schwarzgruen mit blubbernden, aufsteigenden giftgruenen Saeure-Zellen.
        vec2 buv = uv/0.025 - vec2(0.0, skinZeit*0.32);
        vec3 v = voronoiAnim(buv, skinZeit);
        float blase = 1.0 - smoothstep(0.06, 0.42, v.x);
        float ader = 1.0 - smoothstep(0.015, 0.10, v.y);
        float puls = 0.72 + 0.34*sin(skinZeit*2.6 + v.z*6.2832);
        vec3 basis = vec3(0.012, 0.032, 0.015);
        vec3 basisLit = basis*(umgebung + lichtFarbe*nl*(1.0 - schatten));
        vec3 saeure = vec3(0.24, 1.55, 0.05)*blase*puls*0.90
                    + vec3(0.55, 2.05, 0.10)*ader*(0.60 + 0.45*puls);
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 58.0);
        grundfarbe = basis;
        glanzStaerke = 0.68;
        glanzExp = 58.0;
        return basisLit + saeure*zielDaempf + vec3(0.55, 1.0, 0.45)*(glanz*0.95*(1.0 - 0.6*schatten));
    }
    if (art < 48.5)
    {
        // 48: Hologramm - schimmerndes Cyan/Violett mit laufenden Scanlinien und periodischem Glitch-Streifen.
        float scan = 0.68 + 0.32*sin(fragLokal.y*340.0 - skinZeit*8.5);
        float laufBalken = pow(max(0.0, 0.5 + 0.5*sin(fragLokal.z*9.0 - skinZeit*2.6)), 8.0);
        // Kurzer periodischer Glitch alle ~4 Sekunden (auch sichtbar beim Showcase-Wert skinZeit = 4.2)
        float zyklus = fract((skinZeit + 0.4)*0.25);
        float glitchFenster = smoothstep(0.02, 0.06, zyklus)*(1.0 - smoothstep(0.18, 0.24, zyklus));
        float streifenId = floor(fragLokal.y*95.0 + floor(skinZeit*14.0)*0.37);
        float glitchStreifen = glitchFenster*step(0.76, hash12(vec2(streifenId, floor(skinZeit*8.0))));
        float gitter = 1.0 - smoothstep(0.04, 0.09, min(abs(fract(uv.x*75.0) - 0.5), abs(fract(uv.y*75.0) - 0.5)));
        vec3 holoTon = mix(vec3(0.05, 0.95, 1.45), vec3(0.95, 0.18, 1.65), clamp(fresnel*1.15 + laufBalken*0.45, 0.0, 1.0));
        vec3 basis = vec3(0.015, 0.040, 0.085);
        vec3 basisLit = basis*(umgebung + lichtFarbe*nl*(1.0 - schatten));
        vec3 emit = holoTon*(0.38 + 0.82*fresnel + 0.55*laufBalken + 0.28*gitter)*scan;
        // Chromatischer Cyan/Magenta-Farbversatz im Glitch-Streifen
        vec3 glitchFarbe = mix(vec3(0.05, 1.95, 2.20), vec3(2.10, 0.12, 1.65), step(0.5, fract(fragLokal.z*38.0 + skinZeit*9.0)));
        emit = mix(emit, glitchFarbe, glitchStreifen*0.85);
        grundfarbe = basis;
        glanzStaerke = 0.55;
        glanzExp = 48.0;
        return basisLit + emit*zielDaempf;
    }
    if (art < 49.5)
    {
        // 49: DunkleMaterie - rotierender tiefviolett-magentafarbener Energie-Strudel mit hellen Kristall-Rissen.
        vec2 zentrum = uv - vec2(0.08, 0.0);
        float rDist = length(zentrum);
        float wirbel = skinZeit*0.48 + 3.8/(rDist + 0.22);
        vec2 gedreht = dreh2(wirbel*0.38)*zentrum;
        float n1 = fbm(gedreht*14.0 + vec2(skinZeit*0.30, -skinZeit*0.22));
        float n2 = fbm(dreh2(-skinZeit*0.32)*uv*19.0 + vec2(n1*2.4, -n1*1.8));
        vec3 v = voronoiZelle((uv + vec2(n1 - 0.5, n2 - 0.5)*0.018)/0.029, 0.95);
        float riss = 1.0 - smoothstep(0.008, 0.095, v.y);
        float rissKern = 1.0 - smoothstep(0.0, 0.032, v.y);
        float rissPuls = 0.55 + 0.65*pow(max(0.0, sin(skinZeit*2.4 + n1*5.0 + v.z*6.2832)), 2.0);
        vec3 kern = vec3(0.012, 0.004, 0.026);
        vec3 strudel = vec3(0.32, 0.03, 0.85)*smoothstep(0.25, 0.78, n1)
                     + vec3(1.18, 0.08, 1.05)*smoothstep(0.45, 0.88, n2);
        vec3 kristall = vec3(1.55, 0.55, 2.20)*riss*rissPuls + vec3(2.25, 1.85, 2.55)*rissKern*rissPuls;
        vec3 randGlanz = vec3(0.45, 0.14, 0.88)*(0.25 + 0.85*fresnel);
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 72.0);
        grundfarbe = vec3(0.02, 0.01, 0.04);
        glanzStaerke = 1.05;
        glanzExp = 72.0;
        return kern*(umgebung + lichtFarbe*nl*(1.0 - schatten))
             + randGlanz
             + (strudel*0.85 + kristall*1.05)*zielDaempf
             + vec3(0.88, 0.68, 1.0)*(glanz*1.5*(1.0 - 0.55*schatten));
    }

    // --- Reaktive Skins (50..51) ---
    if (art < 50.5)
    {
        // 50: Ueberhitzt - dunkler gebuersteter Stahl mit Kuehlstruktur; Hitze glimmt vom Lauf (+z) & aus Rissen.
        float h = clamp(skinHitze, 0.0, 1.0);
        float schliff = 0.88 + 0.14*rauschen(vec2(uv.x*220.0, uv.y*30.0));
        // Kuehlrippen + feine thermische Risse
        vec3 v = voronoiZelle(uv/0.026, 0.90);
        float riss = 1.0 - smoothstep(0.012, 0.125, v.y);
        float gitter = (1.0 - smoothstep(0.08, 0.18, abs(fract((uv.x + uv.y*0.4)*38.0) - 0.5)))*0.55;
        float struktur = max(riss, gitter);
        // Lauf/vorderer Bereich heizt zuerst auf und breitet sich nach hinten aus
        float vorn = smoothstep(-0.24, 0.36, fragLokal.z);
        float flimmer = 0.92 + 0.08*sin(skinZeit*11.5 + uv.x*42.0 + fbm(uv*24.0)*6.0);
        float temp = clamp((h*1.30 - (1.0 - vorn)*0.68 + struktur*0.36*h)*flimmer, 0.0, 1.25);
        // Schwarzkoerper-Glutverlauf: dunkelrot -> feuerorange -> weissgluehendes Gelb
        vec3 glut = vec3(0.0);
        glut = mix(glut, vec3(0.85, 0.035, 0.005), smoothstep(0.14, 0.44, temp));
        glut = mix(glut, vec3(1.85, 0.42, 0.02), smoothstep(0.42, 0.76, temp));
        glut = mix(glut, vec3(2.45, 1.78, 0.58), smoothstep(0.76, 1.15, temp));
        float glutAnteil = smoothstep(0.14, 0.34, temp)*(0.55 + 0.75*struktur);
        vec3 stahl = vec3(0.055, 0.058, 0.066)*schliff*(1.0 - struktur*0.35);
        vec3 r = reflect(-zumAuge, normale);
        vec3 spiegel = mix(vec3(0.05, 0.05, 0.06), vec3(0.45, 0.48, 0.52), smoothstep(-0.3, 0.7, r.y));
        vec3 basisLit = stahl*(umgebung + lichtFarbe*nl*(1.0 - schatten)) + spiegel*(0.16 + 0.35*fresnel);
        grundfarbe = stahl;
        glanzStaerke = 0.58;
        glanzExp = 48.0;
        return basisLit + glut*(glutAnteil*zielDaempf);
    }

    // 51: SerienEnergie - High-Tech-Platten mit Energie-Linien; Stufe 1 Blau, Stufe 2 Violett, Stufe 3 Gold-Rot + Risse!
    float st = clamp(skinStufe, 0.0, 1.0);
    float zu2 = smoothstep(0.28, 0.42, st);
    float zu3 = smoothstep(0.63, 0.77, st);
    // Geometrische High-Tech-Kanaele und Hex-Zellen
    vec4 wb = wabenGitter(uv/0.022);
    float hexLinie = 1.0 - smoothstep(0.022, 0.065, wb.x);
    float hauptKanal = 1.0 - smoothstep(0.003, 0.009, abs(uv.y - 0.004 + 0.012*sin(uv.x*18.0)));
    float energieMuster = max(hexLinie*0.75, hauptKanal);
    // Geschwindigkeit und Farbe steigen mit der Kill-Stufe
    float tempo = mix(mix(1.6, 3.2, zu2), 5.4, zu3);
    float welle = 0.55 + 0.45*sin(fragLokal.z*18.0 - skinZeit*tempo);
    vec3 blau = vec3(0.08, 0.78, 1.65);
    vec3 violett = vec3(1.28, 0.16, 1.92);
    vec3 goldRot = vec3(2.15, 0.52, 0.06);
    vec3 energieTon = mix(mix(blau, violett, zu2), goldRot, zu3);
    // Ab Stufe 3: zusaetzliche heisse Energie-Risse ueber die gesamte Waffe
    vec3 vr = voronoiZelle(uv/0.030, 0.94);
    float riss3 = (1.0 - smoothstep(0.008, 0.09, vr.y))*zu3;
    float rissPuls = 0.65 + 0.45*sin(skinZeit*5.8 + vr.z*6.2832);
    vec3 panzer = vec3(0.022, 0.026, 0.036)*(0.92 + 0.12*rauschen(uv*200.0));
    vec3 basisLit = panzer*(umgebung + lichtFarbe*nl*(1.0 - schatten))
                  + energieTon*(0.10 + 0.35*fresnel)*(0.35 + 0.45*st);
    float staerke = mix(mix(0.75, 1.05, zu2), 1.35, zu3);
    vec3 emit = energieTon*(energieMuster*welle*staerke)
              + mix(vec3(2.2, 0.32, 0.04), vec3(2.5, 1.75, 0.28), welle)*(riss3*rissPuls*1.15);
    grundfarbe = panzer;
    glanzStaerke = 0.65;
    glanzExp = 52.0;
    return basisLit + emit*zielDaempf;
}

void main()
{
    float art = fragArt;
    if (art > 9.5 && art < 11.5)
    {
        if (ausblendSchwelle(gl_FragCoord.xy) < (art - 10.0)/0.9) discard;
        art = 1.0;
    }

    // Leuchtende Teile (Muendungsfeuer, Leuchtspur, Laser, Lampen): ohne Licht und Schatten,
    // im HDR-Bild leicht ueber 1.0 fuer dezentes Leuchten (Bloom).
    if (art < 0.5)
    {
        vec3 hell = fragFarbe;
        if (waermebild > 0.5)
        {
            hell = vec3(dot(hell, vec3(0.30, 0.59, 0.11)));
            finalColor = vec4(hell, 1.0);
        }
        else
        {
            finalColor = vec4(hell*2.15, 1.0);
        }
        return;
    }

    vec3 normale = normalize(fragNormale);
    vec3 zumLicht = -lichtRichtung;
    float abstand = length(augPosition - fragPosition);

    vec3 grundfarbe = fragFarbe;
    float glanzStaerke = 0.0;
    float glanzExp = 24.0;
    float metallSpiegel = 0.0;
    if (art > 1.5 && art < 2.5) grundfarbe *= rasterFaktor(normale, abstand);
    if (art > 3.5 && art < 6.5)
    {
        grundfarbe = musterFarbe(grundfarbe, art);
        float korn = rauschen(musterFlaeche()*210.0);
        grundfarbe *= 0.94 + 0.12*korn;
        glanzStaerke = 0.16;
        glanzExp = 24.0;
        metallSpiegel = 0.06;
    }
    if (art > 11.5 && art < 17.5) wendeWeltOberflaecheAn(art, abstand, grundfarbe, normale, glanzStaerke, glanzExp);
    if (art > 17.5 && art < 20.5) wendeWaffenOberflaecheAn(art, grundfarbe, normale, glanzStaerke, glanzExp, metallSpiegel);
    if ((art > 20.5 && art < 32.5) || (art > 51.5 && art < 53.5))
    {
        wendeTaktikDesignSkinAn(art, grundfarbe, normale, glanzStaerke, glanzExp, metallSpiegel);
    }

    vec3 zumAuge = normalize(augPosition - fragPosition);
    float nl = max(dot(normale, zumLicht), 0.0);
    vec3 umgebung = mix(bodenFarbe, himmelFarbe, normale.y*0.5 + 0.5);
    float schatten = schattenAnteil(normale, nl);
    vec3 farbe = grundfarbe*(umgebung + lichtFarbe*nl*(1.0 - schatten));
    if (metallSpiegel > 0.001)
    {
        vec3 refl = reflect(-zumAuge, normale);
        float fresnel = pow(1.0 - max(dot(normale, zumAuge), 0.0), 3.0);
        float horizont = exp(-pow((refl.y - 0.08)/0.24, 2.0));
        vec3 spiegelLicht = mix(bodenFarbe*0.9, himmelFarbe*1.75 + lichtFarbe*0.35, smoothstep(-0.35, 0.70, refl.y))
                          + (himmelFarbe + lichtFarbe*0.5)*0.30*horizont;
        vec3 metallTon = mix(vec3(0.55, 0.58, 0.62), grundfarbe*2.4 + vec3(0.12), 0.55);
        farbe += metallTon*spiegelLicht*(metallSpiegel*(0.30 + 0.95*fresnel)*(1.0 - 0.45*schatten));
    }
    if (glanzStaerke > 0.001 && nl > 0.0)
    {
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), glanzExp);
        farbe += lichtFarbe*(glanz*glanzStaerke*(1.0 - schatten));
    }
    if (art > 6.5 && art < 8.5) farbe = glanzFarbe(grundfarbe, art, normale, zumLicht, schatten, umgebung);
    else if (art > 8.5 && art < 9.5)
    {
        // 9: Glaenzende Optik-Linsen und Schutzbrillen (Fresnel-Spiegelung + scharfer Lichtpunkt).
        vec3 refl = reflect(-zumAuge, normale);
        float fresnel = pow(1.0 - max(dot(normale, zumAuge), 0.0), 2.5);
        vec3 himmelSpiegel = mix(vec3(0.08, 0.14, 0.22), vec3(0.82, 0.92, 1.0), smoothstep(-0.2, 0.7, refl.y));
        vec3 halb = normalize(zumLicht + zumAuge);
        float glanz = pow(max(dot(normale, halb), 0.0), 96.0);
        vec3 verguetung = mix(vec3(0.18, 0.48, 0.65), vec3(0.45, 0.26, 0.62), fresnel);
        farbe = grundfarbe*(0.30*umgebung + 0.45*nl*(1.0 - schatten))
              + mix(verguetung, himmelSpiegel, 0.55)*(0.38 + 0.85*fresnel)
              + lichtFarbe*(glanz*2.4*(1.0 - 0.5*schatten));
    }
    else if (art > 32.5 && art < 51.5)
    {
        farbe = berechneSpezialSkin(art, grundfarbe, normale, zumLicht, zumAuge, schatten, umgebung, glanzStaerke, glanzExp);
    }

    // Taschenlampe: heller Kegel, der mit der Entfernung schwaecher wird.
    if (lampeStaerke > 0.0)
    {
        vec3 vonLampe = fragPosition - lampeOrt;
        float d = max(length(vonLampe), 0.05);
        vec3 r = vonLampe/d;
        float kegel = smoothstep(0.90, 0.985, dot(r, lampeRichtung));
        float auftreffen = max(dot(normale, -r), 0.0);
        farbe += grundfarbe*vec3(1.0, 0.95, 0.82)*(lampeStaerke*kegel*auftreffen/(1.0 + 0.10*d + 0.02*d*d));
    }

    // Gegner- und Mitspieler-Taschenlampen im Stromausfall (bis zu 6 dynamische Spotlights).
    if (gegnerLampenAnzahl > 0)
    {
        for (int i = 0; i < gegnerLampenAnzahl; ++i)
        {
            vec3 vonLampe = fragPosition - gegnerLampeOrtWeite[i].xyz;
            float weite = gegnerLampeOrtWeite[i].w;
            float d2 = dot(vonLampe, vonLampe);
            if (d2 >= weite*weite) continue;
            float d = sqrt(max(d2, 0.0025));
            vec3 r = vonLampe/d;
            float randCos = gegnerLampeFarbe[i].w;
            float kegel = smoothstep(randCos, min(randCos + 0.115, 0.992), dot(r, gegnerLampeRichtStaerke[i].xyz));
            if (kegel <= 0.001) continue;
            float normDist = d/weite;
            float abfall = (1.0 - normDist)*(1.0 - normDist)/(1.0 + 0.08*d + 0.018*d2);
            float auftreffen = 0.15 + 0.85*max(dot(normale, -r), 0.0);
            farbe += grundfarbe*gegnerLampeFarbe[i].rgb*(gegnerLampeRichtStaerke[i].w*kegel*abfall*auftreffen);
        }
    }

    // Kurze Lichtblitze von Muendungsfeuer und Explosionen (M5b, Schritt 7) + Werkstatt-Lampen.
    for (int i = 0; i < punktLichterAnzahl; ++i)
    {
        vec3 zumBlitz = punktLichtOrtRadius[i].xyz - fragPosition;
        float radius = punktLichtOrtRadius[i].w;
        float d2 = dot(zumBlitz, zumBlitz);
        if (d2 >= radius*radius) continue;
        float d = sqrt(max(d2, 0.0025));
        vec3 richt = zumBlitz/d;
        float normDist = d/radius;
        float abfall = (1.0 - normDist)*(1.0 - normDist)/(1.0 + 0.18*d2);
        float winkel = 0.25 + 0.75*max(dot(normale, richt), 0.0);
        farbe += grundfarbe*punktLichtFarbe[i].rgb*(abfall*winkel);
        if (glanzStaerke > 0.001)
        {
            vec3 halb = normalize(richt + zumAuge);
            float spec = pow(max(dot(normale, halb), 0.0), glanzExp);
            farbe += punktLichtFarbe[i].rgb*(abfall*spec*glanzStaerke*0.60);
        }
    }

    // Leichter Dunst in der Ferne.
    float nebel = 1.0 - exp(-abstand*nebelDichte);
    farbe = mix(farbe, nebelFarbe, nebel);

    // Waermebild: alles grau, Figuren hell (auch in der Ferne); Leucht-Skins stoeren nicht.
    if (waermebild > 0.5)
    {
        float grau = min(dot(farbe, vec3(0.30, 0.59, 0.11)), 1.25);
        farbe = vec3(0.04 + 0.30*grau);
        if (art > 2.5 && art < 3.5) farbe = vec3(1.0, 0.98, 0.90)*(0.80 + 0.20*nl);
    }

    // Lineare HDR-Ausgabe: Tone Mapping und Gamma laufen danach im Nachbearbeitungs-Shader.
    finalColor = vec4(max(farbe, vec3(0.0)), 1.0);
}

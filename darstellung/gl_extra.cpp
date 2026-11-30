#include "darstellung/gl_extra.h"

// raylib bringt die OpenGL-Funktionsliste (glad) mit und lädt sie beim Start.
// Hier wird nur die Kopfdatei eingebunden; die Funktionen selbst stecken in raylib.
#include "external/glad.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace milly {

MsaaZiel erzeugeMsaaZiel(int breite, int hoehe, int gewuenschteProben, bool hdr) {
    MsaaZiel ziel;
    ziel.breite = std::max(breite, 1);
    ziel.hoehe = std::max(hoehe, 1);
    ziel.hdr = hdr;

    GLint maxProben = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &maxProben);
    const int proben = std::clamp(gewuenschteProben, 1, static_cast<int>(maxProben));
    const GLenum farbFormat = hdr ? GL_RGBA16F : GL_RGBA8;

    glGenFramebuffers(1, &ziel.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, ziel.fbo);

    glGenRenderbuffers(1, &ziel.farbe);
    glBindRenderbuffer(GL_RENDERBUFFER, ziel.farbe);
    if (proben > 1) {
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, proben, farbFormat, ziel.breite, ziel.hoehe);
        GLint geliefert = 1;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &geliefert);
        ziel.proben = std::max(static_cast<int>(geliefert), 1);
    } else {
        glRenderbufferStorage(GL_RENDERBUFFER, farbFormat, ziel.breite, ziel.hoehe);
        ziel.proben = 1;
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ziel.farbe);

    glGenRenderbuffers(1, &ziel.tiefe);
    glBindRenderbuffer(GL_RENDERBUFFER, ziel.tiefe);
    if (proben > 1) {
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, proben, GL_DEPTH_COMPONENT24, ziel.breite, ziel.hoehe);
    } else {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, ziel.breite, ziel.hoehe);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ziel.tiefe);

    const bool vollstaendig = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!vollstaendig) loescheMsaaZiel(ziel);
    return ziel;
}

void loescheMsaaZiel(MsaaZiel& ziel) {
    if (ziel.farbe) glDeleteRenderbuffers(1, &ziel.farbe);
    if (ziel.tiefe) glDeleteRenderbuffers(1, &ziel.tiefe);
    if (ziel.fbo) glDeleteFramebuffers(1, &ziel.fbo);
    ziel = MsaaZiel{};
}

FarbZiel erzeugeFarbZiel(int breite, int hoehe, bool hdr, bool einkanal) {
    FarbZiel ziel;
    ziel.breite = std::max(breite, 1);
    ziel.hoehe = std::max(hoehe, 1);

    glGenTextures(1, &ziel.textur);
    glBindTexture(GL_TEXTURE_2D, ziel.textur);
    if (einkanal) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ziel.breite, ziel.hoehe, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    } else if (hdr) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, ziel.breite, ziel.hoehe, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ziel.breite, ziel.hoehe, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &ziel.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, ziel.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ziel.textur, 0);
    const bool vollstaendig = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!vollstaendig) loescheFarbZiel(ziel);
    return ziel;
}

void loescheFarbZiel(FarbZiel& ziel) {
    if (ziel.fbo) glDeleteFramebuffers(1, &ziel.fbo);
    if (ziel.textur) glDeleteTextures(1, &ziel.textur);
    ziel = FarbZiel{};
}

void loeseAuf(unsigned int vonFbo, unsigned int nachFbo, int breite, int hoehe) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, vonFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, nachFbo);
    glBlitFramebuffer(0, 0, breite, hoehe, 0, 0, breite, hoehe, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void kopiereInsFenster(unsigned int vonFbo, int breite, int hoehe, int fensterBreite, int fensterHoehe) {
    if (!vonFbo || breite <= 0 || hoehe <= 0 || fensterBreite <= 0 || fensterHoehe <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, vonFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    const bool gleichGross = breite == fensterBreite && hoehe == fensterHoehe;
    glBlitFramebuffer(0, 0, breite, hoehe, 0, 0, fensterBreite, fensterHoehe, GL_COLOR_BUFFER_BIT,
                      gleichGross ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ladePufferMitOrphaning(unsigned int vboId, int kapazitaetBytes, const void* daten, int datenBytes) {
    if (!vboId || !daten || datenBytes <= 0 || kapazitaetBytes <= 0) return;
    const int zielBytes = std::max(kapazitaetBytes, datenBytes);
    glBindBuffer(GL_ARRAY_BUFFER, vboId);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(zielBytes), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(datenBytes), daten);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void gpuRahmenMarkierenUndBegrenzen(GpuRahmenBremse& bremse) {
    if (!glFenceSync || !glClientWaitSync || !glDeleteSync) return;
    if (bremse.zaeune[bremse.platz]) {
        glDeleteSync(static_cast<GLsync>(bremse.zaeune[bremse.platz]));
        bremse.zaeune[bremse.platz] = nullptr;
    }
    bremse.zaeune[bremse.platz] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    bremse.platz = (bremse.platz + 1) % 3;
    if (bremse.zaeune[bremse.platz]) {
        GLsync alt = static_cast<GLsync>(bremse.zaeune[bremse.platz]);
        // Maximal 100 ms warten, damit ein hängender Treiber niemals zum Dauer-Deadlock wird.
        glClientWaitSync(alt, GL_SYNC_FLUSH_COMMANDS_BIT, 100ULL * 1000ULL * 1000ULL);
        glDeleteSync(alt);
        bremse.zaeune[bremse.platz] = nullptr;
    }
}

void loescheGpuRahmenBremse(GpuRahmenBremse& bremse) {
    if (glDeleteSync) {
        for (void*& z : bremse.zaeune) {
            if (z) {
                glDeleteSync(static_cast<GLsync>(z));
                z = nullptr;
            }
        }
    } else {
        for (void*& z : bremse.zaeune) z = nullptr;
    }
    bremse.platz = 0;
}

void stelleNurTiefeEin(unsigned int fbo, unsigned int tiefenTextur) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (tiefenTextur) {
        glBindTexture(GL_TEXTURE_2D, tiefenTextur);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float rand[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, rand);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void schattenVersatzAn() {
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 2.5f);
}

void schattenVersatzAus() {
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void loescheFarbeUndTiefeLinear(float r, float g, float b) {
    glDepthMask(GL_TRUE);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void loescheTiefe() {
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void bindeFbo(unsigned int fbo, int breite, int hoehe) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, breite, hoehe);
}

unsigned int erzeugeVollbildVao() {
    unsigned int vao = 0;
    glGenVertexArrays(1, &vao);
    return vao;
}

void loescheVollbildVao(unsigned int& vao) {
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = 0;
}

void zeichneVollbildDreieck(unsigned int vao) {
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

unsigned char* leseFenster(int breite, int hoehe) {
    const std::size_t zeile = static_cast<std::size_t>(breite) * 4;
    unsigned char* roh = static_cast<unsigned char*>(std::malloc(zeile * static_cast<std::size_t>(hoehe)));
    unsigned char* bild = static_cast<unsigned char*>(std::malloc(zeile * static_cast<std::size_t>(hoehe)));
    if (!roh || !bild) {
        std::free(roh);
        std::free(bild);
        return nullptr;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, breite, hoehe, GL_RGBA, GL_UNSIGNED_BYTE, roh);
    // OpenGL liefert die unterste Zeile zuerst: umdrehen und Deckkraft auf voll setzen.
    for (int y = 0; y < hoehe; ++y) {
        std::memcpy(bild + zeile * static_cast<std::size_t>(y), roh + zeile * static_cast<std::size_t>(hoehe - 1 - y), zeile);
    }
    for (std::size_t i = 3; i < zeile * static_cast<std::size_t>(hoehe); i += 4) bild[i] = 255;
    std::free(roh);
    return bild;
}

namespace {
// Einmalige Fehlerprüfung pro neu angelegter Tiefen-Kopie (vermeidet glGetError()-Pipeline-Stalls pro Frame).
unsigned int gTiefeGeprueftVon = 0;
unsigned int gTiefeGeprueftNach = 0;
int gTiefeGeprueftB = 0;
int gTiefeGeprueftH = 0;
bool gTiefeGeprueftOk = true;
} // namespace

TiefenKopie erzeugeTiefenKopie(int breite, int hoehe) {
    gTiefeGeprueftNach = 0;
    TiefenKopie kopie;
    kopie.breite = std::max(breite, 1);
    kopie.hoehe = std::max(hoehe, 1);
    glGenTextures(1, &kopie.textur);
    glBindTexture(GL_TEXTURE_2D, kopie.textur);
    // Gleiches Format wie die Tiefe des Zeichenziels (GL_DEPTH_COMPONENT24), sonst schlägt das Kopieren fehl.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kopie.breite, kopie.hoehe, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &kopie.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, kopie.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, kopie.textur, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const bool vollstaendig = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!vollstaendig) loescheTiefenKopie(kopie);
    return kopie;
}

void loescheTiefenKopie(TiefenKopie& kopie) {
    if (kopie.fbo && kopie.fbo == gTiefeGeprueftNach) gTiefeGeprueftNach = 0;
    if (kopie.fbo) glDeleteFramebuffers(1, &kopie.fbo);
    if (kopie.textur) glDeleteTextures(1, &kopie.textur);
    kopie = TiefenKopie{};
}

bool kopiereTiefe(unsigned int vonFbo, const TiefenKopie& kopie) {
    const bool mussPruefen = (gTiefeGeprueftVon != vonFbo || gTiefeGeprueftNach != kopie.fbo ||
                              gTiefeGeprueftB != kopie.breite || gTiefeGeprueftH != kopie.hoehe);
    if (mussPruefen) {
        while (glGetError() != GL_NO_ERROR) {
        } // alte Fehler vergessen: gemeldet wird nur, was das Kopieren selbst auslöst
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, vonFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, kopie.fbo);
    glBlitFramebuffer(0, 0, kopie.breite, kopie.hoehe, 0, 0, kopie.breite, kopie.hoehe, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    bool ok = gTiefeGeprueftOk;
    if (mussPruefen) {
        ok = glGetError() == GL_NO_ERROR;
        gTiefeGeprueftVon = vonFbo;
        gTiefeGeprueftNach = kopie.fbo;
        gTiefeGeprueftB = kopie.breite;
        gTiefeGeprueftH = kopie.hoehe;
        gTiefeGeprueftOk = ok;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, vonFbo);
    return ok;
}

void weichMischenAn() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void weichMischenAus() {
    mischenNormalMitTiefe();
}

void mischenAusOhneTiefe() {
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void mischenMultiplikativOhneTiefe() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void mischenAdditivOhneTiefe() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void mischenNormalOhneTiefe() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void mischenNormalMitTiefe() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

const char* grafikkartenName() {
    const GLubyte* name = glGetString(GL_RENDERER);
    return name ? reinterpret_cast<const char*>(name) : "unbekannt";
}

const char* openglVersion() {
    const GLubyte* version = glGetString(GL_VERSION);
    return version ? reinterpret_cast<const char*>(version) : "unbekannt";
}

} // namespace milly

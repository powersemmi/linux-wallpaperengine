#include "RenderHandler.h"

using namespace WallpaperEngine::WebBrowser::CEF;

RenderHandler::RenderHandler (WallpaperEngine::Render::Wallpapers::CWeb* webdata) : m_webdata (webdata) { }

void RenderHandler::detach () { this->m_webdata = nullptr; }

// Required by CEF
void RenderHandler::GetViewRect (CefRefPtr<CefBrowser> browser, CefRect& rect) {
    if (this->m_webdata == nullptr) {
	rect = CefRect (0, 0, 1, 1);
	return;
    }

    rect = CefRect (0, 0, this->m_webdata->getWidth (), this->m_webdata->getHeight ());
}

// Will be executed in CEF message loop
void RenderHandler::OnPaint (
    CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList& dirtyRects, const void* buffer,
    const int width, const int height
) {
    if (this->m_webdata == nullptr) {
	return;
    }

    // The texture has the size CWeb::setSize gave it. A paint of another size was rendered for a view
    // size from before the resize (the first one comes at the initial 16x17): uploading it would
    // redefine the texture at that size and leave the wallpaper tiny. Drop it and ask for a new one.
    if (width != this->getWidth () || height != this->getHeight ()) {
	browser->GetHost ()->WasResized ();
	return;
    }

    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, this->texture ());
    glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA_EXT, GL_UNSIGNED_BYTE, buffer);
    glBindTexture (GL_TEXTURE_2D, 0);
}

int RenderHandler::getWidth () const { return this->m_webdata->getWidth (); }

int RenderHandler::getHeight () const { return this->m_webdata->getHeight (); }

// Must be the color texture attached to the wallpaper FBO — not the FBO name
// itself. Binding the FBO id as GL_TEXTURE_2D leaves the wallpaper black.
GLuint RenderHandler::texture () const { return this->m_webdata->getWallpaperTexture (); }
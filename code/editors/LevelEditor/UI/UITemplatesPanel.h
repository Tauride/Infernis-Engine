#pragma once

// Infernis: the Templates window. Templates are the group files under $groups$ (a static object with its smart
// cover, a table with its chairs...); a folder there is a category. Tiles show the templates' thumbnails; a tile is
// dragged into the viewport to place a linked group (as a .group file from the content browser), and a click makes
// it the Group tool's current object.
class UITemplatesPanel
{
public:
	static void Show();
	static void Close();
	static bool IsOpen();
	static void Draw(); // every frame, from the main form
	// The list and the thumbnails are read again on the next frame (a template was saved, a thumbnail made).
	static void Invalidate();
	// The folders under $groups$ that hold templates ("" is the groups folder itself), read again when needed.
	static const xr_vector<xr_string>& Categories();
	// Frees the thumbnails, before the editor shuts the renderer down (they are textures).
	static void Destroy();
};

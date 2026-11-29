#include "wx/wx.h"
#include "wx/grid.h"
#include "wx/renderer.h"
#include "wx/filepicker.h"
#include "gridcellfilepickerrenderer.h"

void GridCellFilePickerRenderer::Draw(wxGrid& grid, wxGridCellAttr& attr, wxDC& dc, const wxRect& rect, int row, int col, bool isSelected)
{
    wxGridCellRenderer::Draw( grid, attr, dc, rect, row, col, isSelected );
    int btnWidth;
#ifdef __WXGTK__
    btnWidth = 28;
#elif __WXMSW__
    btnWidth = 24;
#endif
    wxRect textRect( rect.x, rect.y, rect.width - btnWidth, rect.height );
    wxRect btnRect( rect.GetRight() - btnWidth, rect.y, btnWidth, rect.height );
    SetTextColoursAndFont( grid, attr, dc, isSelected );
    wxString value = grid.GetCellValue( row, col );
    grid.DrawTextRectangle( dc, value, textRect, wxALIGN_LEFT, wxALIGN_CENTRE );
//    wxGridCellStringRenderer::Draw( grid, attr, dc, textRect, row, col, isSelected );
    wxRendererNative::Get().DrawPushButton( &grid, dc, btnRect, 0 );
    dc.SetTextForeground( wxSystemSettings::GetColour( wxSYS_COLOUR_BTNTEXT ) );
    dc.DrawLabel( "Browse...", btnRect, wxALIGN_CENTER );
}

wxGridCellRenderer *GridCellFilePickerRenderer::Clone() const
{
    return new GridCellFilePickerRenderer( *this );
}


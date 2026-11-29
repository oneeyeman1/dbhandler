#pragma once

class WXEXPORT GridCellFilePickerRenderer :  public wxGridCellRenderer
{
public:
    void Draw(wxGrid& grid, wxGridCellAttr& attr, wxDC& dc, const wxRect& rect, int row, int col, bool isSelected) override;
    wxGridCellRenderer* Clone() const override;
};


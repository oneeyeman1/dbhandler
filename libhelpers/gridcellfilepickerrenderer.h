#pragma once

class WXEXPORT GridCellFilePickerRenderer :  public wxGridCellRenderer
{
public:
    void Draw(wxGrid& grid, wxGridCellAttr& attr, wxDC& dc, const wxRect& rect, int row, int col, bool isSelected) override;
    wxGridCellRenderer* Clone() const override;
    const wxRect &GetButtonRect() const { return m_btnRect; }
private:
    wxRect m_btnRect;
};

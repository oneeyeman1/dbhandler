//
//  createdatabase.h
//  libdialogs
//
//  Created by Igor Korot on 6/28/17.
//  Copyright (c) 2017 Igor Korot. All rights reserved.
//

#ifndef __libdialogs__createdatabase__
#define __libdialogs__createdatabase__

class ScrollPanel : public wxPanel
{
public:
    ScrollPanel(wxWindow *parent, ScrolledColumnLabel *cols, int version, bool isPrimary, bool isLog);
    void AddLine(const FileSpec &spec);
    virtual void ScrollWindow(int dx, int dy, const wxRect *rect) override;
    void RefreshHeader();
private:
    ScrolledColumnLabel *m_columns;
    wxFlexGridSizer *paneSizer1;
    bool m_isPrimary, m_isLog;
    size_t m_position;
    int m_version;
};

class WXEXPORT CreateDatabase : public wxDialog
{
public:
    CreateDatabase(wxWindow *parent, const std::wstring &type, const std::wstring &subtype, int serverVersionMaor, int serverVersionMinor, std::unique_ptr<CreateDBOptions> &options);
    // This function is not "const" since the smart pointer will be passed outside
    // and used in a different function. However, since the pointer is unique
    // it cannot be moved from the const function.
    std::unique_ptr<CreateDBOptions> &GetOptions() { return m_opts; }
    wxCollapsiblePane *GetSQLOptons() { return m_options; }
protected:
    void OnCharacterSetChanged(wxCommandEvent &event);
    void OnSQLServerFileSecAdd(wxCommandEvent &event);
    void OnSQLServerFileSecDelete(wxCommandEvent &event);
    void OnOKUpdateUI(wxUpdateUIEvent &event);
    void OnOK(wxCommandEvent &event);
    void OnPersistentLog(wxCommandEvent &event);
    void OnScrolled1Size(wxSizeEvent &event);
    void OnFilegroup(wxCommandEvent &event);
    void OnLog(wxCommandEvent &event);
    void OnMemoryData(wxCommandEvent &evemt);
    void OnCollapsblePaneChanged(wxCollapsiblePaneEvent &event);
    void OnCollationUpdateUI(wxUpdateUIEvent &event);
    void OnLimitCreateDBForPG(wxCommandEvent &event);
private:
    std::unique_ptr<CreateDBOptions> m_opts;
    wxStaticText *m_label1 = nullptr, *m_label2 = nullptr, *m_label3 = nullptr, *m_label4 = nullptr, *m_label5 = nullptr, *m_label6 = nullptr, *m_label7 = nullptr, *m_label8 = nullptr, *m_label9 = nullptr, *m_label10 = nullptr, *m_label11 = nullptr, *m_label12 = nullptr;
    wxFilePickerCtrl *m_SQLiteName = nullptr;
    wxTextCtrl *m_name = nullptr;
    wxCheckBox *m_exist = nullptr;
    wxCollapsiblePane *m_options = nullptr;
    wxCollapsiblePane *m_with = nullptr;
    wxComboBox *m_characterSet = nullptr;
    wxComboBox *m_collations = nullptr;
    wxCheckBox *m_encrypted = nullptr;
    wxComboBox *m_owner = nullptr;
    wxComboBox *m_template = nullptr;
    wxComboBox *m_containment = nullptr;
    wxSpinCtrl *m_connlimit = nullptr;
    wxComboBox *m_tablespace = nullptr;
    wxButton *m_add = nullptr;
    wxButton *m_delete = nullptr;
    wxButton *m_add1 = nullptr;
    wxButton *m_delete1 = nullptr;
    wxButton *m_add2 = nullptr;
    wxButton *m_delete2 = nullptr;
    std::wstring m_type, m_subtype;
    int m_versionMajor, m_versionMinor;
    wxFlexGridSizer *paneSizer1 = nullptr;
    wxComboBox *m_ctype = nullptr;
    wxCheckBox *m_allowConn = nullptr;
    wxChoice *m_access = nullptr;
    wxCheckBox *m_istemplate = nullptr;
    wxDirPickerCtrl *m_dirName1 = nullptr;
    wxChoice *m_fulltext = nullptr;
    wxChoice *m_lang = nullptr;
    wxCheckBox *m_triggers = nullptr;
    wxCheckBox *m_noise = nullptr;
    wxSpinCtrl *m_yearCutoff = nullptr;
    wxCheckBox *m_dbChain = nullptr;
    wxCheckBox *m_trust = nullptr;
    wxDirPickerCtrl *m_dirName2 = nullptr;
    wxCheckBox *m_persistantLog = nullptr;
    wxCheckBox *m_ledger = nullptr;
    wxScrolled<wxWindow> *m_scrolled3 = nullptr;
    wxScrolled<wxWindow> *m_scrolled1 = nullptr;
    wxScrolled<wxWindow> *m_scrolled2 = nullptr;
    int m_position = 12;
    wxCheckBox *m_filegroup = nullptr;
    wxTextCtrl *m_filegroupName = nullptr;
    wxChoice *m_filegroupContains = nullptr;
    wxCheckBox *m_memoryData = nullptr;
    wxCheckBox *m_log = nullptr;
    ScrollPanel *m_panel1 = nullptr, *m_panel2 = nullptr, *m_panel3 = nullptr;
//    wxScrolledWindow *m_canvas1 = nullptr, *m_canvas2 = nullptr, *m_canvas3 = nullptr;
    wxString m_oldValue;
};

#endif /* defined(__libdialogs__createdatabase__) */

#include <map>
#include <vector>
#include <cctype>
#if _MSC_VER >= 1900 || !defined WIN32
#include <mutex>
#endif

#ifndef DBMANAGER_DATABASE
#define DBMANAGER_DATABASE

#define UNUSED(str)
#define DEFAULTLABELALIGNMENT 0
#define DEFAULTHEADINGALIGNMENT 2

#define NO_MORE_ROWS 100

#define DEFAULT_CHARSET         1

#define INTEGER_TYPE 1
#define DOUBLE_TYPE  2
#define STRING_TYPE  3
#define BLOB_TYPE    4
#define WSTRING_TYPE 5

#define WINDOWS 0
#define GTK     1
#define OSX     2
#define QT      3

enum FK_ONUPDATE
{
    NO_ACTION_UPDATE,
    RESTRICT_UPDATE,
    SET_NULL_UPDATE,
    SET_DEFAULT_UPDATE,
    CASCADE_UPDATE
};

enum FK_ONDELETE
{
    NO_ACTION_DELETE,
    RESTRICT_DELETE,
    SET_NULL_DELETE,
    SET_DEFAULT_DELETE,
    CASCADE_DELETE
};
// Character Set, Default Collation, Description
using CharSet = std::tuple<std::wstring, std::wstring, std::wstring>;

using ValidatorSet = std::tuple<int, std::wstring, std::wstring, std::wstring>;

using EditStyleSet = std::tuple<int, int, std::wstring, int, std::wstring>;

struct ColumnFormatDefinitions
{
    std::wstring m_name, m_format, m_oldName;
    int m_type, checksum = 0;
};

struct CreateDBOptions
{
    std::wstring m_name = L"";
    bool m_exist = false;
    virtual ~CreateDBOptions() = default;
};

struct SQLServerCreateDBOptions : public CreateDBOptions
{
    struct FileSpec
    {
        std::wstring m_name, m_fileName, m_measure1, m_measure2, m_measure3, m_filestreamfilename, m_nontransaccess;
        int m_size, m_maxSize, m_growth;
        bool m_isPrimary;
        FileSpec(const std::wstring &name, const std::wstring &fileName, const std::wstring &measure1, const std::wstring &measure2, const std::wstring &measure3, int size, int maxSize, int growth, bool isPrimary) : m_name( name ), m_fileName( fileName ), m_measure1( measure1 ), m_measure2( measure2 ), m_measure3( measure3 ), m_size( size ), m_maxSize( maxSize ), m_growth( growth ), m_isPrimary( isPrimary ) {}
    };
    struct fileGroup
    {
        std::wstring fgName, contaons;
        std::vector<FileSpec> specs;
    };
    struct options
    {
        bool isAutoClose, isAutoCreateStat, isAutoShrink, isAutoUpdateStat, isAutoUpdateStatAsnc;
        bool closeCursor, fsAccess, snapshotIsolation, ansinulldefault, ansinullenabled, ansipadding;
        bool ansiwarnings, arithabort, concatnull, dbchain, dbchainEnabled, datecorrelation, readcomittedsnapshot;
        bool numericroundabort, parameterization, quotedidentifiers, recursivetriggers, trustworthy, servicebroker;
        bool brokerpriority, readonly = false;
        int defaultFulltextLCID, nestedTriggers, transformNoise, twoDigitYear, defaultCursor, pageverify, targetrecovery;
        std::wstring defaultLanguage, fsDirName, brokerid;
    } m_options;
    struct connection
    {
        std::wstring m_mode, m_protocol, m_productName, m_productVersion, m_serverName, m_instanceName;
        std::wstring m_language, m_collation, m_hostName, m_platform, m_osVersion;
        int m_spid, m_packetSize, m_timeout, m_execTimeout, m_cpuCount, m_ram;
        bool m_encrypted;
    } m_connection;
    std::wstring m_containment, m_collation, m_fullText, m_persistentlog, m_defaultDir, m_connectedUser;
    std::vector<FileSpec> m_fileSpecs, m_logs;
    std::vector<fileGroup> m_fileGroups;
    std::vector<std::wstring> m_collations;
    std::vector<std::tuple<int, std::wstring> > m_fullTextSearch, m_langs;
    bool m_ledger, m_trustworthy, m_dbchainib, n_nestedtriggera, m_noisewords;
    int m_twodigityear;
    SQLServerCreateDBOptions(const std::wstring &name, bool exist/*, std::vector<FileSpec> &fileSpec*/)
    {
        m_name = name;
        m_exist = exist;
    }
};

struct PostgresCreateDBOptions : public CreateDBOptions
{
    PostgresCreateDBOptions(const std::wstring &name, bool exist, const std::wstring &owner, const std::wstring &templt, const std::wstring &tblspace, const std::wstring &encoding, const std::wstring &collation, const std::wstring &ctype) : m_role(owner), m_template(templt), m_tablespace(tblspace), m_encoding(encoding), m_collation(collation), m_ctype(ctype)
    {
        m_name = name;
        m_exist = exist;
    }
    std::wstring m_role, m_template, m_encoding, m_collation, m_ctype, m_tablespace;
    std::vector<std::wstring> m_roles, m_templates, m_encodings, m_tablespaces;
    std::vector<std::tuple<std::wstring, std::wstring> > m_collations, m_ctypes;
    int m_connlimit = -1;
    bool m_allowConn = true, m_isTemplate = false;
    virtual ~PostgresCreateDBOptions() { }
};

struct MySQLCreateDBOptions : public CreateDBOptions
{
    std::wstring m_charSet, m_collation;
    bool m_encrypted;
    std::vector<std::unique_ptr<CharSet> > m_charSets;
    std::map<std::wstring, std::vector<std::tuple<std::wstring, bool, bool> > > m_collations;
    MySQLCreateDBOptions(const std::wstring &name, const std::wstring &charSet, const std::wstring &collation, bool encrypted, bool exist = false) : m_charSet( charSet ), m_collation( collation ), m_encrypted( encrypted )
    {
        m_name = name;
        m_exist = exist;
    }
};

struct PKOptions
{
    std::wstring m_name;
    virtual ~PKOptions() = default;
    virtual bool equal(const PKOptions &opts) const { return m_name == opts.m_name; }
    virtual bool notequal(const PKOptions &opts) const { return !( this->equal( opts ) ); }
};

struct SQLitePKOptions : public PKOptions
{
public:
    int m_conflict;
    bool m_autoincrement;
    SQLitePKOptions(const std::wstring &name, int conflict, bool autoinc) : m_conflict( conflict), m_autoincrement( autoinc ) { m_name = name; }
    virtual ~SQLitePKOptions() { }
    virtual bool equal(const PKOptions &opt) const override
    {
        const SQLitePKOptions *options = dynamic_cast<const SQLitePKOptions*>( &opt );
        return m_name == options->m_name && m_conflict == options->m_conflict && m_autoincrement == options->m_autoincrement;
    }
    virtual bool notequal(const PKOptions &opt) const override
    {
        const SQLitePKOptions *options = dynamic_cast<const SQLitePKOptions*>( &opt );
        return !( this->equal( *options ) );
    }
};

struct SQLServerPKOptions : public PKOptions
{
    SQLServerPKOptions(const std::wstring name, bool isClustered, bool padIndex, int fill, bool ignoreDup, bool noRecomp, bool incr, bool rowLocks, bool pageLocks, bool sequential, int delay, const std::wstring &desc, int partition, bool xml) : m_isClustered( isClustered ), m_pad( padIndex ), m_ignoreDup( ignoreDup ), m_norecomp( noRecomp ), m_incremental( incr ), m_rowLocks( rowLocks ), m_pageLocks( pageLocks ), m_sequential( sequential ), m_xml( xml ), m_fill( fill ), m_delay( delay ), m_partitionRegular( partition ), m_desc( desc ) { m_name = name; }
    virtual ~SQLServerPKOptions() {}
    bool m_isClustered, m_pad, m_ignoreDup, m_norecomp, m_incremental, m_rowLocks, m_pageLocks, m_sequential, m_xml;
    int m_fill, m_delay, m_partitionRegular, m_partitionXML;
    std::wstring m_desc;
    std::vector<std::wstring> m_filegroups;
    virtual bool equal(const PKOptions &opt) const override
    {
        const SQLServerPKOptions *options = dynamic_cast<const SQLServerPKOptions*>( &opt );
        return m_name == options->m_name && m_isClustered == options->m_isClustered && m_pad == options->m_pad && m_ignoreDup == options->m_ignoreDup &&
               m_norecomp == options->m_norecomp && m_incremental == options->m_incremental && m_rowLocks == options->m_rowLocks &&
               m_pageLocks == options->m_pageLocks && m_sequential == options->m_sequential && m_xml == options->m_xml &&
               m_fill == options->m_fill && m_delay == options->m_delay && m_partitionRegular == options->m_partitionRegular &&
               m_partitionXML == options->m_partitionXML && m_desc == options->m_desc; }
    virtual bool notequal(const PKOptions &opt) const override
    {
        const SQLServerPKOptions *options = dynamic_cast<const SQLServerPKOptions*>( &opt );
        return !( this->equal( *options ) );
    }
};

struct PostgresPKOptions : public PKOptions
{
    std::wstring m_includeColumns, m_storage, m_type;
    std::wstring m_tablespace;
    bool m_withoutOverlaps, m_cascade;
    PostgresPKOptions(const std::wstring &name, const std::wstring &type, const std::wstring &columns, const std::wstring &storage, const std::wstring &tablespace, bool overlaps, bool cascade) : m_includeColumns( columns ), m_type( type ), m_storage( storage ), m_tablespace( tablespace ), m_withoutOverlaps( overlaps ), m_cascade( cascade ) { m_name = name; }
    virtual ~PostgresPKOptions() { }
    virtual bool equal(const PKOptions &opt) const override
    {
        const PostgresPKOptions *options = dynamic_cast<const PostgresPKOptions*>( &opt );
        return m_name == options->m_name && m_includeColumns == options->m_includeColumns && m_storage == options->m_storage &&
               m_type == options->m_type && m_tablespace == options->m_tablespace;
    }
    virtual bool notequal(const PKOptions &opt) const override
    {
        const PostgresPKOptions *options = dynamic_cast<const PostgresPKOptions*>( &opt );
        return !( this->equal( *options ) );
    }
};

struct MySQLPKOptions : public PKOptions
{
    std::wstring m_indexType, m_parser, m_comment, m_attr1, m_attr2;
    int m_blocksize;
    bool m_isVisible;
    MySQLPKOptions(const std::wstring &name, const std::wstring &indexType, const std::wstring &parser, const std::wstring &comment, int blockSize, bool isVisble, const std::wstring &attr1, const std::wstring &attr2) : m_indexType( indexType ), m_parser( parser ), m_comment( comment ), m_blocksize( blockSize ), m_isVisible( isVisble ), m_attr1( attr1 ), m_attr2( attr2 ) { m_name = name; }
    virtual ~MySQLPKOptions() {};
    virtual bool equal(const PKOptions &opt) const override
    {
        const MySQLPKOptions *options = dynamic_cast<const MySQLPKOptions *>( &opt );
        return m_indexType == options->m_indexType && m_parser == options->m_parser &&
               m_comment == options->m_comment && m_attr1 == options->m_attr1 &&
               m_attr2 == options->m_attr2 && m_blocksize == options->m_blocksize &&
               m_isVisible == options->m_isVisible;
    }
    virtual bool notequal(const PKOptions &opt) const override
    {
        const MySQLPKOptions *options = dynamic_cast<const MySQLPKOptions*>( &opt );
        return !( this->equal( *options ) );
    }
};

struct SQLAnywherePKOptions : public PKOptions
{
    bool m_isClustered;
    SQLAnywherePKOptions(const std::wstring &name, bool isClustered) : m_isClustered( isClustered ) { m_name = name; }
    virtual ~SQLAnywherePKOptions() { }
    virtual bool equal(const PKOptions &opt) const override
    {
        const SQLAnywherePKOptions *options = dynamic_cast<const SQLAnywherePKOptions *>( &opt );
        return m_name == options->m_name && m_isClustered == options->m_isClustered;
    }
    virtual bool notequal(const PKOptions &opt) const override
    {
        const SQLAnywherePKOptions *options = dynamic_cast<const SQLAnywherePKOptions *>( &opt );
        return !( this->equal( *options ) );
    }
};

struct DropIndexOption
{
    int m_maxdop = 0, m_algorythm = 0, m_locks = 0, m_force = false, m_immediate = true;
    bool m_online = false, m_concurrent = false, m_cascade = false;
    std::wstring m_moveto = L"default", m_filestream = L"default";
};

struct TableDefinition
{
    std::wstring schemaName, tableName, catalogName, fullName;
    TableDefinition(const std::wstring &cat, const std::wstring &schema, const std::wstring &table) : schemaName(schema), tableName(table), catalogName(cat)
    {
        if( !cat.empty() )
            fullName = cat + L"." + schema + L"." + table;
        else
            fullName = schema + L"." + table;
    }
    bool operator==(const TableDefinition &def) const
    {
        if( def.schemaName == schemaName && def.tableName == tableName && def.catalogName == catalogName )
            return true;
        else
            return false;
    };
};

struct DataEditFiield
{
    int type, m_precision;
    unsigned long m_size;
    union ValuueType
    {
        void *blobValue;
        int intValue;
        double doubleValue;
        std::string strValue;
        std::wstring stringValue;
        ValuueType() : stringValue()  {}
        ValuueType(int value) : intValue( value ) {}
        ValuueType(double value) : doubleValue( value ) {}
        ValuueType(const std::wstring &value) : stringValue( value ) {}
        ValuueType(const std::string &value) : strValue( value ) {}
        ValuueType(const wchar_t *value) : stringValue( value ) {}
        ValuueType(const void *value) : blobValue( const_cast<void *>( value ) ) {}
        ValuueType(const ValuueType &) = delete;
        ValuueType& operator=(const ValuueType&) = delete;
#if defined _MSC_VER
        __int64 longvalue;
        ValuueType(__int64 value) : longvalue( value ) {}
#else
		long long int longvalue;
		ValuueType(long long int value) : longvalue( value ) {}
#endif
        ~ValuueType() noexcept {}
    } value;

    DataEditFiield(int myvalue) : type( INTEGER_TYPE ), m_precision( 0 ), m_size( 0 ), value( myvalue ) { }

    DataEditFiield(double myvalue, unsigned long size, int precision) : type( DOUBLE_TYPE ), m_precision( precision ), m_size( size ), value( myvalue ) { }

    DataEditFiield(const std::wstring &myvalue) : type( WSTRING_TYPE ), m_precision( 0 ), m_size( 0 ), value( myvalue ) {}

    DataEditFiield(const void *myvalue, int size) : type( BLOB_TYPE ), m_precision( 0 ), m_size( size ), value( myvalue ) {}

    DataEditFiield(const std::string &myvalue) : type( STRING_TYPE ), m_precision( 0 ), m_size( 0 ), value( myvalue ) {}

#if defined _MSC_VER
    DataEditFiield(__int64 myvalue) : type( INTEGER_TYPE ), m_precision( 0 ), m_size( 0 ), value( myvalue ) {}
#else
	DataEditFiield(long long int myvalue) : type( 1 ), value( myvalue ) {}
#endif

    DataEditFiield(const DataEditFiield &field)
    {
        switch( field.type )
        {
        case INTEGER_TYPE:
            value.intValue = field.value.intValue;
            break;
        case DOUBLE_TYPE:
            value.doubleValue = field.value.doubleValue;
            break;
        case WSTRING_TYPE:
            value.stringValue = field.value.stringValue;
            break;
        case BLOB_TYPE:
            value.blobValue = field.value.blobValue;
            break;
        case STRING_TYPE:
            value.strValue = field.value.strValue;
            break;
        }
        type = field.type;
        m_size = field.m_size;
        m_precision = field.m_precision;
    }

    DataEditFiield &operator=(const DataEditFiield &) = delete;

    ~DataEditFiield()
    {
        using std::wstring;
        if( type == WSTRING_TYPE )
            value.stringValue.~wstring();
    }
};

class TableProperties
{
public:
    TableProperties()
    {
        m_comment = L"";
        m_dataFontWeight = 0;
        m_headingFontWeight = 1;
        m_labelFontWeight = 1;
        m_dataFontItalic = false;
        m_headingFontItalic = false;
        m_labelFontItalic = false;
        m_dataFontSize = 8;
        m_headingFontSize = 8;
        m_labelFontSize = 8;
        m_dataFontUnderline = false;
        m_headingFontUnderline = false;
        m_labelFontUnderline = false;
        m_dataFontStrikethrough = false;
        m_headingFontStrikethrough = false;
        m_labelFontStrikethrough = false;
        m_dataFontCharacterSet = -1;
        m_headingFontCharacterSet = -1;
        m_labelFontCharacterSer = -1;
        pkOptions = nullptr;
    }
    void Init(const int id)
    {
        if( id >= 0 && id <= 4 )
            m_osId = id;
        else
        {
            if( id & ( 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 ) ) // Windows
            {
                m_osId = WINDOWS;
            }
            else if( id & ( 1 << 0 | 1 << 1 ) ) // Mac
            {
                m_osId = OSX;
            }
            else // *nix
            {
#ifdef __DBGTK__
                m_osId = GTK;
#elif __DBQT__
                m_osId = QT;
#endif // __DBGTK__
            }
        }
        switch( m_osId )
        {
        case WINDOWS:
            m_dataFontName = L"MS Sans Serif";
            m_headingFontName = L"MS Sans Serif";
            m_labelFontName = L"MS Sans Serif";
            m_dataFontCharacterSet = DEFAULT_CHARSET;
            m_headingFontCharacterSet = DEFAULT_CHARSET;
            m_labelFontCharacterSer = DEFAULT_CHARSET;
            break;
        case GTK:
            m_dataFontName = L"Serif";
            m_headingFontName = L"Serif";
            m_labelFontName = L"Serif";
            break;
        case QT:
            m_dataFontName = L"Cantrell";
            m_headingFontName = L"Cantrell";
            m_labelFontName = L"Cantrell";
            break;
        case OSX:
            m_dataFontName = L"Microsoft Sans Serif";
            m_headingFontName = L"Microsoft Sans Serif";
            m_labelFontName = L"Microsoft Sans Serif";
            break;
        }
    }
    TableProperties(const TableProperties &prop) = default;
    TableProperties &operator=(const TableProperties &right)
    {
        if( this == &right )
            return *this;
        else
        {
            this->m_comment = right.m_comment;
            this->m_dataFontName = right.m_dataFontName;
            this->m_headingFontName = right.m_headingFontName;
            this->m_labelFontName = right.m_labelFontName;
            this->m_dataFontWeight = right.m_dataFontWeight;
            this->m_headingFontWeight = right.m_headingFontWeight;
            this->m_labelFontWeight = right.m_labelFontWeight;
            this->m_dataFontItalic = right.m_dataFontItalic;
            this->m_headingFontItalic = right.m_headingFontItalic;
            this->m_labelFontItalic = right.m_labelFontItalic;
            this->m_dataFontSize = right.m_dataFontSize;
            this->m_headingFontSize = right.m_headingFontSize;
            this->m_labelFontSize = right.m_labelFontSize;
            this->m_dataFontUnderline = right.m_dataFontUnderline;
            this->m_headingFontUnderline = right.m_headingFontUnderline;
            this->m_labelFontUnderline = right.m_labelFontUnderline;
            this->m_dataFontStrikethrough = right.m_dataFontStrikethrough;
            this->m_headingFontStrikethrough = right.m_headingFontStrikethrough;
            this->m_labelFontStrikethrough = right.m_labelFontStrikethrough;
            this->m_dataFontCharacterSet = right.m_dataFontCharacterSet;
            this->m_headingFontCharacterSet = right.m_headingFontCharacterSet;
            this->m_labelFontCharacterSer = right.m_labelFontCharacterSer;
            this->pkOptions = right.pkOptions;
        }
        return *this;
    }
    void SetPKOptions(const std::shared_ptr<PKOptions> &opt) { pkOptions = opt; }
    std::wstring m_comment, m_dataFontName, m_headingFontName, m_labelFontName;
    int m_dataFontSize, m_dataFontEncoding = 0, m_headingFontSize, m_headingFontEncoding = 0, m_labelFontSize, m_labelFontEncoding = 0;
    int m_dataFontPixelSize = 0, m_headingFontPixelSize = 0, m_labelFontPixelSize = 0, m_osId;
    int m_dataFontWeight, m_headingFontWeight, m_labelFontWeight, m_dataFontCharacterSet, m_labelFontCharacterSer, m_headingFontCharacterSet;
    bool m_dataFontUnderline, m_dataFontStrikethrough, m_headingFontUnderline, m_headingFontStrikethrough, m_labelFontUnderline, m_labelFontStrikethrough;
    bool m_dataFontItalic, m_headingFontItalic, m_labelFontItalic;
    std::vector<std::wstring> primaryKey;
    std::shared_ptr<PKOptions> pkOptions = nullptr;
};

struct FieldTableHeadingProperties
{
    std::wstring m_label, m_heading;
    int m_labelAlignment, m_headingAlignment;
};

struct FieldTableDisplayProperties
{
    std::map<int, std::vector<std::pair<std::wstring,std::wstring> > > m_formats;
    std::wstring m_format;
    int m_justify, m_stringCase;
    double m_height, m_width;
    bool m_picture;
};

struct FieldTableValidationProperties
{
    std::wstring m_validator, m_fieldName;
    std::wstring m_initial;
};

struct FieldEditStyle
{
    std::wstring m_style;
};

class FieldProperties
{
public:
    FieldTableHeadingProperties m_heading;
    FieldTableDisplayProperties m_display;
    FieldTableValidationProperties m_validations;
    FieldEditStyle m_styles;
    std::wstring m_comment, m_tag;
};

class TableField
{
public:
    TableField()
    {
        column_name = column_type = full_name = column_defaultValue = L"";
        field_size = -1;
        decimal_size = -1;
        column_isNull = autoIncrement = column_pk = column_fk = false;
        m_props.m_display.m_format.clear();
    }

    TableField(const std::wstring &columnName, const std::wstring &columnType, int size, int decimalsize, const std::wstring &fullName, const std::wstring &columnDefaultValue = L"", const bool columnIsNull = false, bool autoincrement = false, const bool columnPK = false, const bool columnFK = false)
    {
        column_name = columnName;
        column_type = columnType;
        field_size = size;
        decimal_size = decimalsize;
        column_defaultValue = columnDefaultValue;
        column_isNull = columnIsNull;
        autoIncrement = autoincrement;
        column_pk = columnPK;
        column_fk = columnFK;
        full_name = fullName;
        std::wstring temp = columnName;
        std::replace( temp.begin(), temp.end(), L'_', L'.' );
        m_props.m_heading.m_label = temp;
        temp = columnName;
        std::replace( temp.begin(), temp.end(), L'_', L'\n' );
        m_props.m_heading.m_heading = temp;
        m_props.m_heading.m_labelAlignment = DEFAULTLABELALIGNMENT;
        m_props.m_heading.m_headingAlignment = DEFAULTHEADINGALIGNMENT;
        m_props.m_display.m_format.clear();
    }
    const std::wstring &GetFieldName() const { return column_name; }
    const std::wstring &GetFieldType() const { return column_type; }
    const std::wstring &GetDefaultValue() const { return column_defaultValue; }
    bool IsNullAllowed() const { return column_isNull; }
    int GetFieldSize() const { return field_size; }
    int GetPrecision() const { return decimal_size; }
    bool IsPrimaryKey() const { return column_pk; }
    void SetFieldAsPK(bool isPK) { column_pk = isPK; }
    bool IsForeignKey() const { return column_fk; }
    void SetFieldAsFK(bool isFK) { column_fk = isFK; }
    bool IsAutoIncrement() { return autoIncrement; }
    void SetFullType(const std::wstring type) { full_type = type; }
    const std::wstring &GetFullType() const { return full_type; }
    const std::wstring &GetFullName() const { return full_name; }
    FieldProperties &GetFieldProperties() { return m_props; }
    void SetFieldProperties(const FieldProperties &props) { m_props = props; }
    void SetOwnerTable(const std::wstring &schema, const std::wstring &owner, const std::wstring &name)
    {
        schemaName = schema;
        ownerName = owner;
        tableName = name;
    }
    const std::wstring &GetSchemaName() const { return schemaName; }
    const std::wstring &GetOwnerName() const { return ownerName; }
    const std::wstring &GetTableName() const { return tableName; }
private:
    std::wstring column_name, column_type, column_defaultValue, full_type, full_name;
    bool autoIncrement, column_isNull, column_pk, column_fk;
    int field_size, decimal_size;
    FieldProperties m_props;
    std::wstring tableName, schemaName, ownerName;
};

class FKField
{
public:
    FKField(int id, const std::wstring &name, const std::wstring &orig_schema, const std::wstring &table_name, const std::wstring &original_field, const std::wstring &ref_schema, const std::wstring &ref_table, const std::wstring &referenced_field, const std::vector<std::wstring> &origFields, const std::vector<std::wstring> &refFields, FK_ONUPDATE update_constraint, FK_ONDELETE delete_constraint, int match = -1)
    {
        this->fkId = id;
        this->fkName = name;
        this->origSchema = orig_schema;
        this->tableName = table_name;
        this->originalField = original_field;
        this->refSchema = ref_schema;
        this->refTable = ref_table;
        this->referencedField = referenced_field;
        this->updateConstraint = update_constraint;
        this->deleteConstraint = delete_constraint;
        this->origFields = origFields;
        this->refFields = refFields;
        this->match = match;
    }
    bool operator==(const FKField &field)
    {
        auto result = false;
        if( field.GetFKName().empty() && origSchema == field.origSchema && tableName == field.tableName &&
            origFields == field.origFields && refFields == field.refFields )
            result = true;
        return result;
    }
    bool operator==(const std::wstring &name)
    {
        auto result = false;
        if( GetFKName() == name )
            result = true;
        return result;
    }
    int GetForeignKeyId() const { return fkId; }
    const std::wstring &GetFKName() const { return fkName; }
    const std::wstring &GetReferencedTableName() const { return refTable; }
    const std::wstring &GetReferentialSchemaName() const { return refSchema; }
    const std::wstring &GetOriginalFieldName() const { return originalField; }
    const std::vector<std::wstring> &GetOriginalFields() const { return origFields; }
    const std::wstring &GetReferencedFieldName() const { return referencedField; }
    const std::vector<std::wstring> &GetReferencedFields() const { return refFields; }
    FK_ONUPDATE GetOnUpdateConstraint() const { return updateConstraint; }
    FK_ONDELETE GetOnDeleteConstraint() const { return deleteConstraint; }
    int GetMatchOPtion() const { return match; }
    void SetFKName(const std::wstring &name) { fkName = name; }
private:
    int fkId;
    std::wstring tableName, originalField, referencedField, refTable, origSchema, refSchema, fkName;
    std::vector<std::wstring> origFields, refFields;
    FK_ONUPDATE updateConstraint;
    FK_ONDELETE deleteConstraint;
    int match;
    std::wstring m_match;
    bool m_deferrable, m_initiallydeferrable;
};

class DatabaseTable
{
public:
    DatabaseTable() { };
    DatabaseTable(const std::wstring &tableName, const std::wstring &schemaName, const std::vector<TableField *> &tableFields, const std::vector<std::wstring> &pkFelds, const std::map<unsigned long,std::vector<FKField *> > &foreignKeys)
    {
        m_tableName = tableName;
        m_schemaName = schemaName;
        table_fields = tableFields;
        foreign_keys = foreignKeys;
        m_pkFelds = pkFelds;
        m_objectId = 0;
    }

    ~DatabaseTable()
    {
        for( auto iter = table_fields.begin(); iter < table_fields.end(); ++iter )
        {
            delete (*iter);
            (*iter) = nullptr;
        }
        for( auto const &key : foreign_keys )
        {
            for( FKField *it1 : key.second )
            {
                delete it1;
                it1 = nullptr;
            }
        }
    }
    const std::wstring &GetFullName() {return m_fullName; }
    const std::wstring &GetTableName() const { return m_tableName; }
    const std::wstring &GetSchemaName() const { return m_schemaName; }
    const std::wstring &GetCatalog() const { return m_catalogName; }
    void SetCatalog(const std::wstring &catalog) { m_catalogName = catalog; }
    const TableProperties &GetTableProperties() const { return m_props; }
    void SetTableProperties(const TableProperties &prop) { m_props = prop; }
    const std::vector<TableField *> &GetFields() const { return table_fields; }
    const std::map<unsigned long,std::vector<FKField *> > &GetForeignKeyVector() const { return foreign_keys; }
    void SetForeignKeyVector(std::map<unsigned long,std::vector<FKField *> > &fkVec) { foreign_keys = fkVec;}
    unsigned long GetTableId() const { return m_objectId; }
    void SetTableId(unsigned long id) { m_objectId = id; }
    const std::wstring &GetTableOwner() const { return m_owner; }
    void SetTableOwner(const std::wstring &owner) { m_owner = owner; }
    void SetIndexNames(const std::vector<std::wstring> &indexes) { m_indexes = indexes; m_numIndex = m_indexes.size(); }
    const std::vector<std::wstring> &GetIndexNames() const { return m_indexes; }
    void SetNumberOfFields(size_t count) { m_numFields = count; }
    size_t GetNumberOfFields() const { return m_numFields; }
    void SetNumberOfIndexes(int count) { m_numIndex = count; }
    int GetNumberOfIndexes() const { return m_numIndex; }
    void SetFullName(const std::wstring &fullName) { m_fullName = fullName; }
    const std::vector<std::wstring> &GetPKFelds() const { return m_pkFelds; }
    void SetPKFields(const std::vector<std::wstring> &fields) { m_pkFelds = fields; }
    PKOptions &GetPKOptions() const { return *m_props.pkOptions.get(); }
    void SetTableEngine(const std::wstring &engine) { m_engine = engine; }
    const std::wstring &GetTableEngine() const { return m_engine; }
    void DropForeignKey(const std::vector<FKField *> &fieldToRemove)
    {
        for( auto elem = foreign_keys.begin(); elem != foreign_keys.end(); ++elem )
        {
            auto it = std::equal( elem->second.begin(), elem->second.end(), fieldToRemove.begin() );
            if( it )
            {
                for( auto it1 : elem->second )
                    delete (it1);
                foreign_keys.erase( elem );
                break;
            }
        }
    }
    void DropForeignKey(const std::wstring &name)
    {
        for( auto elem : foreign_keys )
        {
            auto it = std::find_if( elem.second.begin(), elem.second.end(),
                      [&name](FKField *f)
                      {
                          return f->operator==( name );
                      } );
            if( it != elem.second.end() )
            {
                delete (*it);
                elem.second.erase( it );
                break;
            }
        }

    }
private:
    std::wstring m_tableName, m_owner, m_schemaName, m_catalogName, m_fullName;
    std::vector<TableField *> table_fields;
    std::map<unsigned long,std::vector<FKField *> > foreign_keys;
    size_t m_numFields;
    int m_numIndex = 0;
    unsigned long m_objectId;
    std::vector<std::wstring> m_indexes;
    TableProperties m_props;
    std::vector<std::wstring> m_pkFelds;
    std::wstring m_engine = L"";
};

struct /*Database::*/Impl
{
    const std::wstring m_desktop;
    std::vector<std::tuple<std::wstring, std::wstring, unsigned int, int, std::wstring> > m_validators;
    std::vector<std::tuple<std::wstring, std::wstring, int> > m_formats;
    static std::mutex my_mutex;
    std::map<std::wstring, std::vector<DatabaseTable *> > m_tables;
    std::map<std::wstring, std::vector<TableDefinition> > m_tableDefinitions;
    std::vector<std::wstring> m_tableNames;
    std::wstring m_dbName, m_type, m_subtype, m_connectString, m_connectedUser;
    std::wstring m_serverVersion, m_serverName;
    std::wstring m_pgLogFile, m_pgLogDir;
    unsigned long m_versionMajor, m_versionMinor, m_versionRevision;
    unsigned long m_clientVersionMajor, m_clientVersionMinor, m_clientVersionRevision;
    const std::wstring &GetConnectedUser() const { return m_connectedUser; };
    void SetConnectedUser(const std::wstring &user) { m_connectedUser = user; };
    const std::wstring &GetDatabaseType() const { return m_type; };
    const std::wstring &GetDatabaseSubtype() const { return m_subtype; };
    void PushTableName(const std::wstring tableName) { m_tableNames.push_back( tableName ); };
    const std::vector<std::wstring> &GetTableNames() const { return m_tableNames; };
    const std::wstring &GetPostgreLogFile() const { return m_pgLogFile; };
    const std::wstring &GetPostgresLogDir() const { return m_pgLogDir; };
};

#ifdef WIN32
class __declspec(dllexport) Database
#else
class Database
#endif
{
protected:
    Impl pimpl;
    const int m_osId;
    bool connectToDatabase, m_isConnected;
    unsigned int m_numOfTables, m_fieldsInRecordSet;
    void ltrim(std::wstring &str) { str.erase( str.begin(), std::find_if( str.begin(), str.end(), [](int ch) { return !std::isspace( ch ); } ) ); };
    void rtrim(std::wstring &str) { str.erase( std::find_if( str.rbegin(), str.rend(), [](int ch) { return !std::isspace( ch ); } ).base(), str.end() ); };
    void trim(std::wstring str) { ltrim( str ); rtrim( str ); };
    virtual bool IsTablePropertiesExist(const DatabaseTable *table, std::vector<std::wstring> &errorMsg) = 0;
    virtual bool IsFieldPropertiesExist(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, std::vector<std::wstring> &errorMsg) = 0;
    virtual bool IsIndexExists(const std::wstring &indexName, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetTableListFromDb(std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetServerVersion(std::vector<std::wstring> &errorMsg) = 0;
    virtual int ServerConnect(std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg) = 0;
//    virtual int AddDropTable(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, long tableId, bool tableAdded, std::vector<std::wstring> &errorMsg) = 0;
public:
    Database(const int osId, const std::wstring &desktop) : pimpl{ desktop }, m_osId( osId ) { }
    virtual ~Database() { }
    const Impl &GetTableVector() const { return pimpl; };
    bool IsConnected() { return m_isConnected; }
    int GetOSId() const { return m_osId; }
    const std::wstring &GetDesktopEnv() const { return pimpl.m_desktop; }
    virtual int Connect(const std::wstring &selectedDSN, std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg) = 0;
    virtual int CreateDatabase(const std::wstring &name, const std::unique_ptr<CreateDBOptions> &opts, std::vector<std::wstring> &errorMsg) = 0;
    virtual int DropDatabase(const std::wstring &name, std::vector<std::wstring> &errorMsg) = 0;
    virtual int Disconnect(std::vector<std::wstring> &errorMsg) = 0;
    virtual int CreateIndex(const std::wstring &command, const std::wstring &index_name, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) = 0;
    virtual int DropIndex(const std::wstring &fullTableName, const std::wstring &indexName, const DropIndexOption &options, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetTableProperties(DatabaseTable *table, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetFieldProperties(const std::wstring &tableName, const std::wstring &schemaName, const std::wstring &ownerName, const std::wstring &fieldName, TableField *field, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetFieldProperties(const std::wstring &table, TableField *field, std::vector<std::wstring> &errorMsg) = 0;
    virtual int SetTableProperties(const DatabaseTable *table, const TableProperties &properties, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg) = 0;
    virtual int SetFieldProperties(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, const FieldProperties &properties, bool isLogOnly, std::wstring &command, std::vector<std::wstring> &errorMsg) = 0;
    virtual int ApplyForeignKey(std::wstring &command, const std::wstring &keyName, DatabaseTable &tableName, const std::vector<std::wstring> &foreignKeyFields, const std::wstring &refTableName, const std::vector<std::wstring> &refKeyFields, int deleteProp, int updateProp, bool logOnly, std::vector<FKField *> &newFK, bool isNew, int match, std::vector<std::wstring> &errorMsg) = 0;
    virtual int DeleteTable(const std::wstring &tableName, std::vector<std::wstring> &errorMsg) = 0;
    virtual int NewTableCreation(std::vector<std::wstring> &errorMsg) = 0;
    virtual int DropForeignKey(std::wstring &command, DatabaseTable *tableName, const std::wstring &keyName, bool logOnly, const std::vector<FKField *> &fkFields, std::vector<std::wstring> &errorMsg) = 0;
    virtual int PrepareStatement(const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) = 0;
    virtual int EditTableData(std::vector<DataEditFiield> &row, std::vector<std::wstring> &errorMsg) = 0;
    virtual int FinalizeStatement(std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetTableCreationSyntax(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &syntax, std::vector<std::wstring> &errorMsg) = 0;
    virtual int AddDropTable(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, bool tableAdded, std::vector<std::wstring> &errors) = 0;
    virtual int AttachDatabase(const std::wstring &catalog, const std::wstring &schema, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetDatabaseNameList(std::vector<std::wstring> &names, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetQueryRow(const std::wstring &query, std::vector<std::wstring> &values) = 0;
    virtual int AddUpdateFormat(bool isAdd, const ColumnFormatDefinitions &format, std::vector<std::wstring> &errorMsg) = 0;
    virtual int CreateUpdateValidationRule(bool isNew, const std::wstring &name, const std::wstring &rule, const int type, const std::wstring &message, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetTablespacesList(std::vector<std::wstring> &list, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetTableFields(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &fields, std::vector<std::wstring> &errors) = 0;
    virtual int EditPrimaryKey(const std::wstring &catalogNamme, const std::wstring &schemaName, const std::wstring &tableName, const std::vector<std::wstring> &newKey, std::shared_ptr<PKOptions> &opts, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetCreateDBOptions(CreateDBOptions &options, std::vector<std::wstring> &errors) = 0;
    virtual int GetFieldStyles(std::map<std::wstring, std::vector<std::shared_ptr<EditStyleSet> > > &styles, std::vector<std::wstring> &errorMsg) = 0;
    virtual int GetValidatorStyle(std::vector<std::shared_ptr<ValidatorSet> > &validators, std::vector<std::wstring> &errorMsg) = 0;
};

#endif


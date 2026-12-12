#ifndef DBMANAGER_ODBC
#define DBMANAGER_ODBC

struct SQLTablesDataBinding
{
    SQLSMALLINT TargetType;
    SQLPOINTER TargetValuePtr;
    SQLINTEGER BufferLength;
    SQLLEN StrLen_or_Ind;
};


#define ENV_ERROR 0
#define CONN_ERROR 1
#define STMT_ERROR 2

#ifdef UNIXODBC
#define TRUE 1
#define FALSE 0
#endif

#ifdef WIN32
class __declspec(dllexport) ODBCDatabase : public Database
#else
class ODBCDatabase : public Database
#endif
{
public:
    ODBCDatabase(const int osId, const std::wstring &desktop);
    virtual ~ODBCDatabase();
    virtual int Connect(const std::wstring &selectedDSN, std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg) override;
    virtual int CreateDatabase(const std::wstring &name, const std::unique_ptr<CreateDBOptions> &opts, std::vector<std::wstring> &errorMsg) override;
    virtual int DropDatabase(const std::wstring &name, std::vector<std::wstring> &errorMsg) override;
    virtual int Disconnect(std::vector<std::wstring> &errorMsg) override;
    void SetWindowHandle(SQLHWND handle);
    void AskForConnectionParameter(bool ask);
    bool GetDriverList(std::map<std::wstring, std::vector<std::wstring> > &driversDSN, std::vector<std::wstring> &errMsg);
    bool AddDsn(SQLHWND hwnd, const std::wstring &driver, std::vector<std::wstring> &errorMsg);
    bool EditDsn(SQLHWND hwnd, const std::wstring &driver, const std::wstring &dsn, std::vector<std::wstring> &errorMsg);
    bool RemoveDsn(const std::wstring &driver, const std::wstring &dsn, std::vector<std::wstring> &errorMsg);
    bool GetDSNList(std::vector<std::wstring> &dsn, std::vector<std::wstring> &errorMsg);
    virtual int CreateIndex(const std::wstring &command, const std::wstring &index_name, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) override;
    virtual int DropIndex(const std::wstring &fullTableName, const std::wstring &indexName, const DropIndexOption &options, std::vector<std::wstring> &errorMsg) override;
    virtual int GetTableProperties(DatabaseTable *table, std::vector<std::wstring> &errorMsg) override;
    virtual int GetFieldProperties(const std::wstring &tableName, const std::wstring &schemaName, const std::wstring &ownerName, const std::wstring &fieldName, TableField *table, std::vector<std::wstring> &errorMsg) override;
    virtual int GetFieldProperties(const std::wstring &table, TableField *field, std::vector<std::wstring> &errorMsg) override;
    virtual int SetTableProperties(const DatabaseTable *table, const TableProperties &properties, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg) override;
    virtual int SetFieldProperties(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, const FieldProperties &field, bool isLogOnly, std::wstring &command, std::vector<std::wstring> &errorMsg) override;
    virtual int ApplyForeignKey(std::wstring &command, const std::wstring &keyName, DatabaseTable &tableName, const std::vector<std::wstring> &foreignKeyFields, const std::wstring &refTableName, const std::vector<std::wstring> &refKeyFields, int deleteProp, int updateProp, bool logOnly, std::vector<FKField *> &newFK, bool isNew, int UNUSED(match), std::vector<std::wstring> &errorMsg) override;
    virtual int DeleteTable(const std::wstring &tableName, std::vector<std::wstring> &errorMsg) override;
    int CreateSystemObjectsAndGetDatabaseInfo(std::vector<std::wstring> &errorMsg);
    virtual int NewTableCreation(std::vector<std::wstring> &errorMsg) override;
    void GetConnectedUser(const std::wstring &dsn, std::wstring &connectedUser);
    void GetConnectionPassword(const std::wstring &dsn, std::wstring &connectionPassword, std::vector<std::wstring> &errorMsg);
    virtual int PrepareStatement(const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) override;
    virtual int EditTableData(std::vector<DataEditFiield> &row, std::vector<std::wstring> &errorMsg) override;
    virtual int FinalizeStatement(std::vector<std::wstring> &errorMsg) override;
    virtual int GetTableCreationSyntax(const std::wstring &catalog, const std::wstring &schema, const std::wstring &tableName, std::vector<std::wstring> &syntax, std::vector<std::wstring> &errorMsg) override;
    virtual int AddDropTable(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, bool tableAdded, std::vector<std::wstring> &errors) override;
    virtual int AttachDatabase(const std::wstring &catalog, const std::wstring &, std::vector<std::wstring> &errorMsg) override;
    virtual int GetDatabaseNameList(std::vector<std::wstring> &names, std::vector<std::wstring> &errorMsg) override;
    virtual int GetQueryRow(const std::wstring &query, std::vector<std::wstring> &values) override;
    virtual int AddUpdateFormat(bool isAdd, const ColumnFormatDefinitions &format, std::vector<std::wstring> &errorMsg) override;
    virtual int GetTablespacesList(std::vector<std::wstring> &list, std::vector<std::wstring> &errorMsg) override;
    virtual int GetTableFields(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &fields, std::vector<std::wstring> &errors) override;
    virtual int EditPrimaryKey(const std::wstring &catalogNamme, const std::wstring &schemaName, const std::wstring &tableName, const std::vector<std::wstring> &newKey, std::shared_ptr<PKOptions> &opts, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg);
    virtual int GetCreateDBOptions(CreateDBOptions &options, std::vector<std::wstring> &errorMsg) override;
    int GetDriverNameFromConfigFile(const std::wstring &desc, std::wstring &driverName);
    int GetDSNKeys(const std::wstring &dsn, std::map<std::wstring, std::wstring> &values);
    int SaveDSNData(const std::wstring &dsn, const std::map<std::wstring, std::wstring> &values, std::vector<std::wstring> &errorMsg);
    int ConnectionTest(const std::wstring &dsn, const std::wstring &uid, const std::wstring &password, std::vector<std::wstring> &errorMsg);
    virtual int GetFieldStyles(std::map<std::wstring, std::vector<std::shared_ptr<EditStyleSet> > > &m_styles, std::vector<std::wstring> &errors) override;
    virtual int GetValidatorStyle(std::vector<std::shared_ptr<ValidatorSet> > &validators, std::vector<std::wstring> &errorMsg) override;
    int SQLServerGetDefaultDataPath(std::wstring &defPath, std::vector<std::wstring> &errorMsg);
    int GetCreateDBParams(std::vector<std::wstring> errors);
protected:
    struct ODBCImpl;
    ODBCImpl *odbc_pimpl;
    int GetDriverForDSN(SQLWCHAR *dsn, SQLWCHAR *driver, std::vector<std::wstring> &errorMsg);
    int MonitorSchemaChanges(std::vector<std::wstring> &errorMsg);
    int GetSQLStringSize(SQLWCHAR *str);
    void str_to_uc_cpy(std::wstring &dest, const SQLWCHAR *src);
    void uc_to_str_cpy(SQLWCHAR *dest, const std::wstring &src);
    void copy_uc_to_uc(SQLWCHAR *dest, SQLWCHAR *src);
    int mystrlen(SQLWCHAR *ptr);
    bool equal(SQLWCHAR *dest, SQLWCHAR *src);
    int GetErrorMessage(std::vector<std::wstring> &errorMsg, int type, SQLHSTMT stmt = 0);
    int GetDSNErrorMessage(std::vector<std::wstring> &errorMsg);
    virtual int GetTableListFromDb(std::vector<std::wstring> &errorMsg) override;
    virtual bool IsTablePropertiesExist(const DatabaseTable *table, std::vector<std::wstring> &errorMsg) override;
    virtual bool IsFieldPropertiesExist(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, std::vector<std::wstring> &errorMsg) override;
    virtual bool IsIndexExists(const std::wstring &indexName, const std::wstring &catalogName, const std::wstring &schema_name, const std::wstring &tableName, std::vector<std::wstring> &errorMsg) override;
    int GetTableId(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, long &tableId, std::vector<std::wstring> &errorMsg);
    int GetTableOwner(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, std::wstring &owner, std::vector<std::wstring> &errorMsg);
    void SetFullType(TableField *field);
    virtual int GetServerVersion(std::vector<std::wstring> &errorMsg) override;
    int CreateIndexesOnPostgreConnection(std::vector<std::wstring> &errorMsg);
    int GetFieldProperties(const SQLWCHAR *tableName, const SQLWCHAR *schemaName, const SQLWCHAR *ownerName, const SQLWCHAR *fieldName, TableField *field, std::vector<std::wstring> &errorMsg);
    virtual int ServerConnect(std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg) override;
    virtual int DropForeignKey(std::wstring &command, DatabaseTable *tableName, const std::wstring &keyName, bool logOnly, const std::vector<FKField *> &foreignKey, std::vector<std::wstring> &errorMsg) override;
    virtual int CreateUpdateValidationRule(bool isNew, const std::wstring &name, const std::wstring &rule, const int type, const std::wstring &message, std::vector<std::wstring> &errorMsg) override;
private:
    SQLHENV m_env = 0;
    SQLHDBC m_hdbc = 0;
    SQLHSTMT m_hstmt = 0;
    SQLHWND m_handle;
    bool m_ask;
    SQLUSMALLINT m_statementsNumber;
    bool m_oneStatement;
    SQLWCHAR *m_connectString;
    int m_maxIdLen;
    SQLSMALLINT m_valueType = SQL_C_WCHAR, m_paramType = SQL_WCHAR;
};

struct ODBCDatabase::ODBCImpl
{
    std::wstring m_currentTableOwner, m_driverName;
};

#endif

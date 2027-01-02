#if _MSC_VER >= 1900
#pragma comment(lib, "legacy_stdio_definitions.lib")
#endif
#ifdef WIN32
#include <windows.h>
#endif
#ifndef WIN32
#include <sstream>
#endif

#if defined __WXMSW__ && defined __MEMORYLEAKS__
#include <vld.h>
#endif

#include <map>
#include <set>
#include <vector>
#include <string>
#include <algorithm>
#include <memory>
#include <sstream>
#include <regex>
#ifdef _IODBCUNIX_FRAMEWORK
#include "iODBC/sql.h"
#include "iODBC/sqlext.h"
#include "iODBCinst/odbcinst.h"
#else
#include <sql.h>
#include <sqlext.h>
#include <odbcss.h>
#include <odbcinst.h>
#endif
#include "sqlserverscript.h"
#include "string.h"
#include "database.h"
#include "database_odbc.h"

std::mutex Impl::my_mutex;

ODBCDatabase::ODBCDatabase(const int osId, const std::wstring &desktop) : Database( osId, desktop )
{
    m_env = 0;
    m_hdbc = 0;
    m_hstmt = 0;
    odbc_pimpl = nullptr;
    m_oneStatement = false;
    m_connectString = nullptr;
    m_isConnected = false;
    connectToDatabase = false;
    m_fieldsInRecordSet = 0;
}

ODBCDatabase::~ODBCDatabase()
{
    RETCODE ret;
    std::vector<std::wstring> errorMsg;
    delete[] m_connectString;
    m_connectString = nullptr;
    delete odbc_pimpl;
    odbc_pimpl = nullptr;
    if( m_hdbc != 0 )
    {
        ret = SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
        if( ret != SQL_SUCCESS )
            GetErrorMessage( errorMsg, CONN_ERROR );
        m_hdbc = 0;
        if( m_env != 0 )
        {
            ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            if( ret != SQL_SUCCESS )
                GetErrorMessage( errorMsg, ENV_ERROR );
            m_env = 0;
        }
    }
}

bool ODBCDatabase::GetDriverList(std::map<std::wstring, std::vector<std::wstring> > &driversDSN, std::vector<std::wstring> &errMsg)
{
    bool result = true;
    std::wstring s1, s2, error, dsn_result;
    SQLWCHAR driverDesc[1024], driverAttributes[256], dsn[SQL_MAX_DSN_LENGTH+1], dsnDescr[255];
    SQLSMALLINT attr_ret;
    SWORD pcbDSN, pcbDesc;
    SQLSMALLINT descriptionLength;
    SQLUSMALLINT direction = SQL_FETCH_FIRST, direct = SQL_FETCH_FIRST;
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_ENV, SQL_NULL_HENV, &m_env ), ret1, ret2;
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        result = false;
        GetErrorMessage( errMsg, ENV_ERROR );
    }
    else
    {
        ret = SQLSetEnvAttr( m_env, SQL_ATTR_ODBC_VERSION, (void *) SQL_OV_ODBC3, 0 );
        if( ret != SQL_SUCCESS )
        {
            result = false;
            GetErrorMessage( errMsg, ENV_ERROR );
        }
        else
        {
            while( ( ret1 = SQLDrivers( m_env, direction, driverDesc, sizeof( driverDesc ) - 1, &descriptionLength, driverAttributes, sizeof( driverAttributes ), &attr_ret ) ) == SQL_SUCCESS )
            {
                str_to_uc_cpy( s1, driverDesc );
                while( ( ret2 = SQLDataSources( m_env, direct, dsn, SQL_MAX_DSN_LENGTH, &pcbDSN, dsnDescr, 254, &pcbDesc ) ) == SQL_SUCCESS )
                {
                    str_to_uc_cpy( s2, dsnDescr );
                    if( s1 == s2 )
                    {
                        str_to_uc_cpy( dsn_result, dsn  );
                        driversDSN[s1].push_back( dsn_result );
                        dsn_result = L"";
                    }
                    direct = SQL_FETCH_NEXT;
                    s2 = L"";
                }
                if( ret2 != SQL_SUCCESS && ret2 != SQL_NO_DATA )
                {
                    result = false;
                    GetErrorMessage( errMsg, ENV_ERROR, m_env );
                    driversDSN.clear();
                    break;
                }
                else
                {
                    direction = SQL_FETCH_FIRST;
                    direct = SQL_FETCH_FIRST;
                }
                if( driversDSN.find( s1 ) == driversDSN.end() )
                    driversDSN[s1].push_back( L"" );
                if( ret2 == SQL_NO_DATA )
                    ret2 = SQL_SUCCESS;
                direction = SQL_FETCH_NEXT;
                s1 = L"";
            }
            if( ret1 != SQL_SUCCESS && ret1 != SQL_NO_DATA )
            {
                result = false;
                driversDSN.clear();
                GetErrorMessage( errMsg, ENV_ERROR );
            }
        }
    }
    return result;
}

bool ODBCDatabase::GetDSNList(std::vector<std::wstring> &dsns, std::vector<std::wstring> &errorMsg)
{
    bool result = false;
    SQLWCHAR dsn[SQL_MAX_DSN_LENGTH+1], dsnDescr[255];
    SQLSMALLINT direct = SQL_FETCH_FIRST;
    SWORD pcbDSN, pcbDesc;
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_ENV, SQL_NULL_HENV, &m_env );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, ENV_ERROR );
        result = true;
    }
    else
    {
        ret = SQLSetEnvAttr( m_env, SQL_ATTR_ODBC_VERSION, (void *) SQL_OV_ODBC3, 0 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, ENV_ERROR );
            result = true;
        }
        else
        {
            ret = SQLDataSources( m_env, direct, dsn, SQL_MAX_DSN_LENGTH, &pcbDSN, dsnDescr, 254, &pcbDesc );
            while( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
            {
                std::wstring s1;
                str_to_uc_cpy( s1, dsn );
                dsns.push_back( s1 );
                direct = SQL_FETCH_NEXT;
                ret = SQLDataSources( m_env, direct, dsn, SQL_MAX_DSN_LENGTH, &pcbDSN, dsnDescr, 254, &pcbDesc );
            }
            if( ret != SQL_SUCCESS && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, ENV_ERROR );
                result = true;
            }
        }
    }
    ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
    if( ret != SQL_SUCCESS && ret != SQL_NO_DATA )
    {
        GetErrorMessage( errorMsg, ENV_ERROR );
        result = true;
    }
    return result;
}

bool ODBCDatabase::AddDsn(SQLHWND hwnd, const std::wstring &driver, std::vector<std::wstring> &errorMsg)
{
    bool result = true;
    std::wstring error;
    SQLWCHAR buf[256];
    SQLWCHAR temp1[512];
    memset( temp1, 0, 512 );
    memset( buf, 0, 256 );
    uc_to_str_cpy( temp1, driver );
    BOOL ret = SQLConfigDataSource( hwnd, ODBC_ADD_DSN, temp1, buf );
    if( !ret )
    {
        GetDSNErrorMessage( errorMsg );
        if( !errorMsg.empty() )
            result = false;
    }
    return result;
}

bool ODBCDatabase::EditDsn(SQLHWND hwnd, const std::wstring &driver, const std::wstring &dsn, std::vector<std::wstring> &errorMsg)
{
    bool result = true;
    SQLWCHAR temp1[1024];
    SQLWCHAR temp2[1024];
    memset( temp1, 0, 1024 );
    memset( temp2, 0, 1024 );
    uc_to_str_cpy( temp1, driver );
    uc_to_str_cpy( temp2, L"DSN=" );
    uc_to_str_cpy( temp2, dsn );
    BOOL ret= SQLConfigDataSource( hwnd, ODBC_CONFIG_DSN, temp1, temp2 );
    if( !ret )
    {
        GetDSNErrorMessage( errorMsg );
        if( !errorMsg.empty() )
            result = false;
    }
    return result;
}

bool ODBCDatabase::RemoveDsn(const std::wstring &driver, const std::wstring &dsn, std::vector<std::wstring> &errorMsg)
{
    bool result = true;
    SQLWCHAR temp1[1024];
    SQLWCHAR temp2[1024];
    memset( temp1, 0, 1024 );
    memset( temp2, 0, 1024 );
    uc_to_str_cpy( temp1, driver );
    uc_to_str_cpy( temp2, L"DSN=" );
    uc_to_str_cpy( temp2, dsn );
    BOOL ret= SQLConfigDataSource( NULL, ODBC_REMOVE_DSN, temp1, temp2 );
    if( !ret )
    {
        GetDSNErrorMessage( errorMsg );
        if( !errorMsg.empty() )
            result = false;
    }
    return result;
}

void ODBCDatabase::SetWindowHandle(SQLHWND handle)
{
    m_handle = handle;
}

void ODBCDatabase::AskForConnectionParameter(bool ask)
{
    m_ask = ask;
}

int ODBCDatabase::GetErrorMessage(std::vector<std::wstring> &errorMsg, int type, SQLHSTMT stmt)
{
    RETCODE ret;
    SQLWCHAR sqlstate[20], msg[SQL_MAX_MESSAGE_LENGTH];
    SQLINTEGER native_error;
    SQLSMALLINT i = 1, msglen, option = SQL_HANDLE_STMT;
    SQLHANDLE handle = m_hstmt;
    switch( type )
    {
        case ENV_ERROR:
            option = SQL_HANDLE_ENV;
            handle = m_env;
            break;
        case STMT_ERROR:
            option = SQL_HANDLE_STMT;
            handle = stmt == 0 ? m_hstmt : stmt;
            break;
        case CONN_ERROR:
            option = SQL_HANDLE_DBC;
            handle = stmt == 0 ? m_hdbc : stmt;
            break;
    }
    while( ( ret = SQLGetDiagRec( option, handle, i, sqlstate, &native_error, msg, sizeof( msg ), &msglen ) ) == SQL_SUCCESS )
    {
        std::wstring state;
        str_to_uc_cpy( state, sqlstate );
        if( state != L"HYC00" )
        {
            std::wstring strMsg;
            str_to_uc_cpy( strMsg, msg );
            errorMsg.push_back( strMsg );
        }
        i++;
    }
    return 0;
}

int ODBCDatabase::GetDSNErrorMessage(std::vector<std::wstring> &errorMsg)
{
    WORD i = 1, cbErrorMsgMax = SQL_MAX_MESSAGE_LENGTH, pcbErrorMsg;
    SQLWCHAR errorMessage[512];
    DWORD pfErrorCode;
    RETCODE ret;
    while( ( ret = SQLInstallerError( i, &pfErrorCode, errorMessage, cbErrorMsgMax, &pcbErrorMsg ) ) == SQL_SUCCESS )
    {
        if( pfErrorCode != ODBC_ERROR_USER_CANCELED )
        {
            std::wstring strMsg;
            i++;
            str_to_uc_cpy( strMsg, errorMessage );
            errorMsg.push_back( strMsg );
        }
        else break;
    }
    return 0;
}

void ODBCDatabase::uc_to_str_cpy(SQLWCHAR *dest, const std::wstring &src)
{
    const wchar_t *temp = src.c_str();
    while( *dest )
    {
        dest++;
    }
    while( *temp )
    {
        *dest = *temp;
        dest++;
        temp++;
    }
    *dest++ = '\0';
    *dest = '\0';
}

void ODBCDatabase::str_to_uc_cpy(std::wstring &dest, const SQLWCHAR *src)
{
    while( src && *src )
    {
        dest += *src++;
    }
}

bool ODBCDatabase::equal(SQLWCHAR *dest, SQLWCHAR *src)
{
    bool eq = true;
    while( *dest && eq )
        if( *src++ != *dest++ )
            eq = false;
    return eq;
}

void ODBCDatabase::copy_uc_to_uc(SQLWCHAR *dest, SQLWCHAR *src)
{
    while( *dest )
        dest++;
    while( *src )
        *dest++ = *src++;
    *dest = 0;
}

int ODBCDatabase::GetSQLStringSize(SQLWCHAR *str)
{
    int ret = 1;
    while( *str++ )
        ret++;
    return ret;
}

int ODBCDatabase::GetDriverForDSN(SQLWCHAR *dsn, SQLWCHAR *driver, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
/*    SQLWCHAR entry[50];
    memset( entry, '\0', 50 );
    SQLWCHAR defValue[50];
    memset( defValue, '\0', 50 );
    SQLWCHAR retBuffer[256];
    memset( retBuffer, '\0', 256 );
    SQLWCHAR fileName[16];
    memset( fileName, '\0', 16 );
    uc_to_str_cpy( entry, L"Driver" );
    uc_to_str_cpy( defValue, L"" );
    uc_to_str_cpy( retBuffer, L"" );
    uc_to_str_cpy( fileName, L"odbcinst.ini" );
    int ret = SQLGetPrivateProfileString( dsn, entry, defValue, retBuffer, 256, fileName );*/
    bool found = false;
    RETCODE ret1;
    SQLUSMALLINT direct = SQL_FETCH_FIRST;
    SWORD pcbDSN, pcbDesc;
    SQLWCHAR dsnDescr[255], dsnRead[SQL_MAX_DSN_LENGTH + 1];
    ret1 = SQLDataSources( m_env, direct, dsnRead, SQL_MAX_DSN_LENGTH, &pcbDSN, dsnDescr, 254, &pcbDesc );
    while( ( ret1 == SQL_SUCCESS || ret1 == SQL_SUCCESS_WITH_INFO ) )
    {
        if( equal( dsn, dsnRead ) )
        {
            found = true;
            break;
        }
        direct = SQL_FETCH_NEXT;
        ret1 = SQLDataSources( m_env, direct, dsnRead, SQL_MAX_DSN_LENGTH, &pcbDSN, dsnDescr, 254, &pcbDesc );
    }
    if( ret1 != SQL_SUCCESS && ret1 != SQL_NO_DATA )
    {
        GetErrorMessage( errorMsg, ENV_ERROR );
        result = 1;
    }
    else
    {
        if( found )
            copy_uc_to_uc( driver, dsnDescr );
    }
    return result;
}

int ODBCDatabase::CreateDatabase(const std::wstring &name, const std::unique_ptr<CreateDBOptions> &opts, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    auto exists = false;
    std::wstring qry = L"CREATE DATABASE ", qry1, qry0 = L"";
    if( opts->m_exist )
    {
        if( pimpl.m_subtype == L"PostgreSQL" )
            qry0 = L"SELECT 1 FROM pg_database WHERE datname = ?";
        else if( pimpl.m_subtype == L"Microsoft SQL Server" )
            qry0 = L"SELECT 1 FROM sys.databases WHERE name = ?";
        else
            qry += L"IF NOT EXISTS ";
    }
    qry += name;
    if( pimpl.m_subtype == L"MySQL" )
    {
        auto options = dynamic_cast<MySQLCreateDBOptions *>( opts.get() );
        if( options->m_charSet != L"Default" )
        {
            qry += L" CHARACTER SET = " + options->m_charSet;
            qry += L" COLLATE = " + options->m_collation;
        }
        if( options->m_encrypted )
            qry += L" ENCRYPTION = 'Y'";
        qry1 = L"USE " + name;
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        auto withPresent = false;
        auto options = dynamic_cast<PostgresCreateDBOptions *>( opts.get() );
        std::wstring with = L"";
        if( options->m_role != L"Default" )
        {
            with += L"OWNER = " + options->m_role;
            withPresent = true;
        }
        if( options->m_template != L"Default" )
        {
            if( withPresent )
                with += L" ";
            with += L"TEMPLATE = " + options->m_template;
            withPresent = true;
        }
        if( options->m_encoding != L"Default" )
        {
            if( withPresent )
                with += L" ";
            with += L"ENCODING = " + options->m_encoding;
            withPresent = true;
        }
        if( options->m_collation != L"Default" )
        {
            if( withPresent )
                with += L" ";
            with += L"LC_COLLATE = " + options->m_collation;
            withPresent = true;
        }
        if( options->m_ctype != L"Default" )
        {
            if( withPresent )
                with += L" ";
            with += L"LC_CTYPE = " + options->m_ctype;
            withPresent = true;
        }
        if( options->m_tablespace != L"Default" )
        {
            if( withPresent )
                with += L" ";
            with += L"TABLESPACE = " + options->m_tablespace;
            withPresent = true;
        }
        if( !options->m_allowConn && ( pimpl.m_versionMajor > 9 && pimpl.m_versionMinor >= 5 ) || ( pimpl.m_versionMajor >= 10 ) )
        {
            if( withPresent )
                with += L" ";
            with += L"ALLOW_CONNECTIONS = false";
            withPresent = true;
        }
        if( options->m_connlimit != -1 )
        {
            if( withPresent )
                with += L" ";
            with += L"CONNECTION LIMIT = " + std::to_wstring( options->m_connlimit );
            withPresent = true;
        }
        if( options->m_isTemplate && ( pimpl.m_versionMajor > 9 && pimpl.m_versionMinor >= 5 ) || ( pimpl.m_versionMajor >= 10 ) )
        {
            if( withPresent )
                with += L" ";
            with += L"IS_TEMPLATE = true";
            withPresent = true;
        }
        if( !with.empty() )
            qry += L" WITH " + with;
    }
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        auto options = dynamic_cast<SQLServerCreateDBOptions *>( opts.get() );
        if( pimpl.m_versionMajor >= 11 )
            qry += L" COMTANMENT " + options->m_containment;
        qry += L" ON";
    }
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !qry0.empty() )
    {
        std::unique_ptr<SQLWCHAR[]> query( new SQLWCHAR[qry0.length() + 2] );
        memset( query.get(), '\0', qry0.length() + 2 );
        uc_to_str_cpy( query.get(), qry0 );
        ret = SQLPrepare( m_hstmt, query.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        std::unique_ptr<SQLWCHAR[]> newDBName( new SQLWCHAR[name.length() + 2] );
        memset( newDBName.get(), '\0', name.length() + 2 );
        uc_to_str_cpy( newDBName.get(), name );
        if( !result )
        {
            SQLLEN cbDBName = SQL_NTS;
            ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, name.length(), 0, newDBName.get(), 0, &cbDBName );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLExecute( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
            else if( ret != SQL_NO_DATA )
                exists = true;
        }
    }
    std::unique_ptr<SQLWCHAR[]> query( new SQLWCHAR[qry.length() + 2] );
    memset( query.get(), '\0', qry.length() + 2 );
    uc_to_str_cpy( query.get(), qry );
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, query.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        query.reset( new SQLWCHAR[qry1.length() + 2] );
        memset( query.get(), '\0', qry1.length() + 2 );
        uc_to_str_cpy( query.get(), qry1 );
        ret = SQLExecDirect( m_hstmt, query.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    else
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( m_hstmt )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::DropDatabase(const std::wstring &name, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring qry = L"DROP DATABASE " + name;
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> query( new SQLWCHAR[qry.length() + 2] );
        memset( query.get(), '\0', qry.length() + 2 );
        uc_to_str_cpy( query.get(), qry );
        ret = SQLExecDirect( m_hstmt, query.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( m_hstmt )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::Connect(const std::wstring &selectedDSN, std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg)
{
    int result = 0, bufferSize = 1024;
    std::vector<SQLWCHAR *> errorMessage;
    SQLWCHAR connectStrIn[sizeof(SQLWCHAR) * 255], driver[1024], dsn[1024], dbType[1024] = {};
    SQLSMALLINT OutConnStrLen;
    SQLRETURN ret;
    SQLUSMALLINT options;
    SQLWCHAR *user = nullptr, *password = nullptr;
    SQLWCHAR driverName[1024];
    SQLWCHAR dbName[1024], userName[1024], serverName[1024];
    std::wstring connectingDSN, connectingUser = L"", connectingPassword = L"";
    pimpl.m_type = L"ODBC";
    pimpl.m_pgLogFile = L"";
    if( !odbc_pimpl )
        odbc_pimpl = new ODBCImpl;
    std::wstring::size_type pos = selectedDSN.find( L';' );
    if( pos == std::wstring::npos )
        connectingDSN = selectedDSN;
    else
    {
        std::wstring temp = selectedDSN.substr( selectedDSN.find( L"DSN=" ) + 4 );
        connectingDSN = temp.substr( 0, temp.find( L";") );
//        connectingDSN = selectedDSN.substr( 0, pos );
        temp = temp.substr( temp.find( L"UID=" ) + 4 );
        connectingUser = temp.substr( 0, temp.find( L";" ) );
        temp = temp.substr( temp.find( L"PWD=" ) + 4 );
        connectingPassword = temp.substr( 0, temp.find( L";" ) );
        user = new SQLWCHAR[connectingUser.length() + 2];
        password = new SQLWCHAR[connectingPassword.length() + 2];
        memset( user, '\0', connectingUser.length() + 2 );
        memset( password, '\0', connectingPassword.length() + 2 );
        uc_to_str_cpy( user, connectingUser );
        uc_to_str_cpy( password, connectingPassword );
    }
    m_connectString = new SQLWCHAR[sizeof(SQLWCHAR) * 1024];
    memset( dsn, 0, sizeof( dsn ) );
    memset( connectStrIn, 0, sizeof( connectStrIn ) );
    memset( driver, 0, sizeof( driver ) );
    uc_to_str_cpy( dsn, connectingDSN.c_str() );
    ret = SQLAllocHandle( SQL_HANDLE_ENV, SQL_NULL_HENV, &m_env );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        errorMsg.push_back( L"Failed to allocate memory for the connection" );
        return 1;
    }
    if( !result )
    {
        ret = SQLSetEnvAttr( m_env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER) SQL_OV_ODBC3, SQL_IS_INTEGER );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, ENV_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
            return 1;
        }
    }
    if( !result )
    {
        ret = SQLAllocHandle( SQL_HANDLE_DBC, m_env, &m_hdbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, ENV_ERROR );
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
            return 1;
        }
    }
    if( !result )
    {
        if( !GetDriverForDSN( dsn, driver, errorMsg ) )
        {
            std::unique_ptr<SQLWCHAR[]> tempPostgres( new SQLWCHAR[13] );
            memset( tempPostgres.get(), '\0', 13 );
            uc_to_str_cpy( tempPostgres.get(), L"PostgreSQL " );
            if( connectStrIn[0] == '\0' )
            {
                uc_to_str_cpy( connectStrIn, L"DSN=" );
                uc_to_str_cpy( connectStrIn, connectingDSN.c_str() );
            }
            if( equal( tempPostgres.get(), driver ) )
                uc_to_str_cpy( connectStrIn, L";UseServerSidePrepare=1;ShowSystemTables=1;" );
            std::wstring tempmySQL;
            str_to_uc_cpy( tempmySQL, driver );
            if( tempmySQL.find( L"myodbc" ) != std::wstring::npos )
                uc_to_str_cpy( connectStrIn, L";NO_SCHEMA=0;NO_CATALOG=0" );
            if( user && password )
            {
                uc_to_str_cpy( connectStrIn, L";UID=" );
                copy_uc_to_uc( connectStrIn, user );
                uc_to_str_cpy( connectStrIn, L";PWD=" );
                copy_uc_to_uc( connectStrIn, password );
            }
            delete[] user;
            user = nullptr;
            delete[] password;
            password = nullptr;
            ret = SQLSetConnectAttr( m_hdbc, SQL_LOGIN_TIMEOUT, (SQLPOINTER)50, 0 );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, 2 );
                result = 1;
                SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
                m_hdbc = 0;
                SQLFreeHandle( SQL_HANDLE_ENV, m_env );
                m_env = 0;
            }
        }
    }
    if( !result )
    {
#ifdef _WIN32
        options = m_ask ? SQL_DRIVER_COMPLETE : SQL_DRIVER_NOPROMPT;
#else
        options = SQL_DRIVER_NOPROMPT;
#endif
        ret = SQLDriverConnect( m_hdbc, m_handle, connectStrIn, SQL_NTS, m_connectString, 1024, &OutConnStrLen, options );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
        if( ret == SQL_NO_DATA )
        {
            ret = SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
            errorMsg.push_back( L"Connection cancelled" );
            return 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pimpl.m_connectString, m_connectString );
        ret = SQLGetInfo( m_hdbc, SQL_DBMS_NAME, dbType, (SQLSMALLINT) bufferSize, (SQLSMALLINT *) &bufferSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pimpl.m_subtype, dbType );
        bufferSize = 1024;
        ret = SQLGetInfo( m_hdbc, SQL_DRIVER_NAME, driverName, 1024, (SQLSMALLINT *) &bufferSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( odbc_pimpl->m_driverName, driverName );
        bufferSize = 1024;
        ret = SQLGetInfo( m_hdbc, SQL_DATABASE_NAME, dbName, (SQLSMALLINT) bufferSize, (SQLSMALLINT *) &bufferSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pimpl.m_dbName, dbName );
        bufferSize = 1024;
        ret = SQLGetInfo( m_hdbc, SQL_SERVER_NAME, serverName, (SQLSMALLINT) bufferSize, (SQLSMALLINT *) &bufferSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pimpl.m_serverName, serverName );
        bufferSize = 1024;
        ret = SQLGetInfo( m_hdbc, SQL_USER_NAME, userName, (SQLSMALLINT) bufferSize, (SQLSMALLINT *) &bufferSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
            SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
            m_hdbc = 0;
            SQLFreeHandle( SQL_HANDLE_ENV, m_env );
            m_env = 0;
        }
    }
    if( !result && pimpl.m_subtype == L"Adaptive Server Enterprise" )
    {
        std::unique_ptr<SQLWCHAR> qry( new SQLWCHAR[200] );
        ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( !result )
        {
            memset( qry.get(), '\0', 200 );
            uc_to_str_cpy( qry.get(), L"USE master" );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            memset( qry.get(), '\0', 200 );
            uc_to_str_cpy( qry.get(), L"sp_dboption tempdb, 'allow nulls by default', 'true'" );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            memset( qry.get(), '\0', 200 );
            std::wstring temp = L"sp_dboption ";
            temp += pimpl.m_dbName;
            temp += L", 'allow nulls by default', 'true'";
            uc_to_str_cpy( qry.get(), temp );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            memset(  qry.get(), '\0', 200 );
            uc_to_str_cpy( qry.get(), L"sp_dboption tempdb, 'ddl in tran', 'true'" );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            memset(  qry.get(), '\0', 200 );
            std::wstring temp = L"sp_dboption ";
            temp += pimpl.m_dbName;
            temp += L", 'ddl in tran', 'true'";
            uc_to_str_cpy( qry.get(), temp );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            memset( qry.get(), '\0', 200 );
            std::wstring temp = L"USE " + pimpl.m_dbName;
            uc_to_str_cpy( qry.get(), temp );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pimpl.m_connectedUser, userName );
        if( pimpl.m_subtype == L"ACCESS" )
        {
            pimpl.m_dbName = pimpl.m_dbName.substr( pimpl.m_dbName.find_last_of( L'\\' ) + 1 );
            pimpl.m_dbName = pimpl.m_dbName.substr( 0, pimpl.m_dbName.find( L'.' ) );
        }
        if( !pimpl.m_dbName.empty() )
            connectToDatabase = true;
        if( !result && GetServerVersion( errorMsg ) )
        {
            result = 1;
        }
    }
    if( !result )
    {
        if( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor < 10 )
        {
            m_valueType = SQL_C_CHAR;
            m_paramType = SQL_CHAR;
        }
        result = MonitorSchemaChanges( errorMsg );
    }
    if( !result )
    {
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[200] );
                memset( qry1.get(), '\0', 200 );
                uc_to_str_cpy( qry1.get(), L"ALTER DATABASE " + pimpl.m_dbName + L" SET ALLOW_SNAPSHOT_ISOLATION ON" );
                ret = SQLExecDirect( m_hstmt, qry1.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
                m_hstmt = 0;
            }
        }
    }
/*****************************************/
    if( !result )
    {
        ret = SQLSetConnectAttr( m_hdbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER) FALSE, 0 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        if( !connectToDatabase )
        {
            if( pimpl.m_subtype != L"Oracle" || pimpl.m_versionMajor > 11 )
            {
                if( ServerConnect( dbList, errorMsg ) )
                {
                    result = 1;
                }
            }
        }
    }
    if( !result )
    {
        if( CreateSystemObjectsAndGetDatabaseInfo( errorMsg ) )
        {
            result = 1;
        }
    }
    if( result )
    {
        for( std::vector<SQLWCHAR *>::iterator it = errorMessage.begin(); it != errorMessage.end(); it++ )
        {
            std::wstring strMsg;
            str_to_uc_cpy( strMsg, (*it) );
            errorMsg.push_back( strMsg );
        }
    }
    else
        m_isConnected = true;
    return result;
}

int ODBCDatabase::CreateSystemObjectsAndGetDatabaseInfo(std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::vector<std::wstring> queries, queries2, queries3;
    if( pimpl.m_subtype == L"Microsoft SQL Server" ) // MS SQL SERVER
    {
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sysobjects WHERE name='abcatcol' AND xtype='U') CREATE TABLE abcatcol(abc_tnam nvarchar(129) NOT NULL, abc_tid integer, abc_ownr nvarchar(129) NOT NULL, abc_cnam nvarchar(129) NOT NULL, abc_cid smallint, abc_labl nvarchar(254), abc_lpos smallint, abc_hdr nvarchar(254), abc_hpos smallint, abc_itfy smallint, abc_mask nvarchar(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn nvarchar(31), abc_bmap char(1), abc_init nvarchar(254), abc_cmnt nvarchar(254), abc_edit nvarchar(31), abc_tag nvarchar(254) );" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sys.indexes WHERE name = 'abcatc_x' AND object_id = OBJECT_ID('abcatcol') ) CREATE UNIQUE INDEX abcatc_x ON abcatcol( abc_tnam ASC, abc_ownr ASC, abc_cnam ASC ) WITH (IGNORE_DUP_KEY = ON);" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sysobjects WHERE name='abcatedt' AND xtype='U') CREATE TABLE abcatedt(abe_name nvarchar(30) NOT NULL, abe_edit nvarchar(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work nvarchar(32) );" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sys.indexes WHERE name = 'abcate_x' AND object_id = OBJECT_ID('abcatedt') ) CREATE UNIQUE INDEX abcate_x ON abcatedt( abe_name ASC, abe_seqn ASC ) WITH (IGNORE_DUP_KEY = ON);" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sysobjects WHERE name='abcatfmt' AND xtype='U') CREATE TABLE abcatfmt(abf_name nvarchar(30) NOT NULL, abf_frmt nvarchar(254), abf_type smallint, abf_cntr integer );" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sys.indexes WHERE name = 'abcatf_x' AND object_id = OBJECT_ID('abcatfmt') ) CREATE UNIQUE INDEX abcatf_x ON abcatfmt( abf_name ASC ) WITH (IGNORE_DUP_KEY = ON);" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sysobjects WHERE name='abcattbl' AND xtype='U') CREATE TABLE abcattbl(abt_os tinyint, abt_tnam nvarchar(129) NOT NULL, abt_tid integer, abt_ownr nvarchar(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl nchar(1), abd_funl nchar(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce nchar(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl nchar(1), abh_funl nchar(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce nchar(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl nchar(1), abl_funl nchar(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce nchar(18), abt_cmnt nvarchar(254) );" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sys.indexes WHERE name = 'abcatt_x' AND object_id = OBJECT_ID('abcattbl')) CREATE UNIQUE INDEX abcatt_x ON abcattbl( abt_os ASC, abt_tnam ASC, abt_ownr ASC );");
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sysobjects WHERE name='abcatvld' AND xtype='U') CREATE TABLE abcatvld(abv_name nvarchar(30) NOT NULL, abv_vald nvarchar(254), abv_type smallint, abv_cntr integer, abv_msg nvarchar(254) );" );
        queries.push_back( L"IF NOT EXISTS (SELECT * FROM sys.indexes WHERE name = 'abcatv_x' AND object_id = OBJECT_ID('abcatvld') ) CREATE UNIQUE INDEX abcatv_x ON abcatvld( abv_name ASC ) WITH (IGNORE_DUP_KEY = ON);" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='(General)') INSERT INTO abcatfmt VALUES( '(General)', '(General)', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='0') INSERT INTO abcatfmt VALUES( '0', '0', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='0.00') INSERT INTO abcatfmt VALUES( '0.00', '0.00', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='#.##0') INSERT INTO abcatfmt VALUES( '#.##0', '#.##0', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='#.##0,00') INSERT INTO abcatfmt VALUES( '#.##0,00', '#.##0,00', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='$#.##0;[$#.##0]') INSERT INTO abcatfmt VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='$#.##0;[RED][$#.##0]') INSERT INTO abcatfmt VALUES( '$#.##0;[RED][$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='$#.##0,00;[$#.##0,00]') INSERT INTO abcatfmt VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='$#.##0,00;[RED][$#.##0,00]') INSERT INTO abcatfmt VALUES( '$#.##0,00;[RED][$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='0%') INSERT INTO abcatfmt VALUES( '0%', '0%', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='0.00%') INSERT INTO abcatfmt VALUES( '0.00%', '0.00%', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='0.00E+00') INSERT INTO abcatfmt VALUES( '0.00E+00', '0.00E+00', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='m/d/yy') INSERT INTO abcatfmt VALUES( 'm/d/yy', 'm/d/yy', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='d-mmm-yy') INSERT INTO abcatfmt VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='d-mmm') INSERT INTO abcatfmt VALUES( 'd-mmm', 'd-mmm', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='mmm-yy') INSERT INTO abcatfmt VALUES( 'mmm-yy', 'mmm-yy', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='h:mm AM/PM') INSERT INTO abcatfmt VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='h:mm:ss AM/PM') INSERT INTO abcatfmt VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='h:mm:ss') INSERT INTO abcatfmt VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='Phone_format') INSERT INTO abcatfmt VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='m-d-yy') INSERT INTO abcatfmt VALUES( 'm-d-yy', 'm-d-yy', 84, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='soc_sec_number') INSERT INTO abcatfmt VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='mm/dd/yyyy') INSERT INTO abcatfmt VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='salary') INSERT INTO abcatfmt VALUES( 'salary', '$###,##0.00', 81, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatfmt WHERE abf_name='mm-dd-yyyy') INSERT INTO abcatfmt VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatvld WHERE abv_name='Multiple_of_100') INSERT INTO abcatvld VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ');" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatvld WHERE abv_name='Positive_number') INSERT INTO abcatvld VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0');");
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatvld WHERE abv_name='Y_or_N') INSERT INTO abcatvld VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '');");
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatvld WHERE abv_name='must_be_number') INSERT INTO abcatvld VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '');");
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatvld WHERE abv_name='valid status') INSERT INTO abcatvld VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '');");
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='###-##-####' AND abe_seqn=1) INSERT INTO abcatedt VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='###,###.00' AND abe_seqn=1) INSERT INTO abcatedt VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='#####' AND abe_seqn=1) INSERT INTO abcatedt VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='BenefitsCheckBox' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='BenefitsCheckBox' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='BenefitsCheckBox' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=4) INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=5) INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=6) INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=7) INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=8) INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=9) INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=10) INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=11) INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=12) INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=13) INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=14) INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=15) INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=16) INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Color List' AND abe_seqn=17) INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Customers' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Customers' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Customers' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Day Care' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Day Care' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Day Care' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MM/YY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MM/YY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MM/YY HH:MM:SS:FFFFFF' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MM/YYYY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MM/YYYY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MMM/YY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DD/MMM/YY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DDD/YY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DDD/YY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DDD/YYYY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='DDD/YYYY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Department List' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Department List' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Department List' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Dollars with cents' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=4) INSERT INTO abcatedt VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=5) INSERT INTO abcatedt VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=6) INSERT INTO abcatedt VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Employee Status' AND abe_seqn=7) INSERT INTO abcatedt VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='employees' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='employees' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='employees' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Financial Codes' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Financial Codes' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Financial Codes' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Health Insurance' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Health Insurance' AND abe_seqn=2) INSERT INTO abcatedt VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='Health Insurance' AND abe_seqn=3) INSERT INTO abcatedt VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS:FFF' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS:FFFFFF' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='JJJ/YY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='JJJ/YY HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='JJJ/YYYY' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"IF NOT EXISTS( SELECT * FROM abcatedt WHERE abe_name='HH:MM:SS' AND abe_seqn=1) INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
    }
    if( pimpl.m_subtype == L"ACCESS" )
    {
        queries.push_back( L"SELECT name FROM MSysObjects WHERE type IN (1, 4, 6) AND name = 'abcatcol';" );
        queries.push_back( L"CREATE TABLE abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254), PRIMARY KEY( abc_tnam, abc_ownr, abc_cnam ));" );
        queries.push_back( L"SELECT name FROM MSysObjects WHERE type IN (1, 4, 6) AND name = 'abcatedt';" );
        queries.push_back( L"CREATE TABLE abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32), PRIMARY KEY( abe_name, abe_seqn ));" );
    }
    if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"PostgreSQL" )
    {
        queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatcol(abc_tnam varchar(129) NOT NULL, abc_tid integer, abc_ownr varchar(129) NOT NULL, abc_cnam varchar(129) NOT NULL, abc_cid smallint, abc_labl varchar(254), abc_lpos smallint, abc_hdr varchar(254), abc_hpos smallint, abc_itfy smallint, abc_mask varchar(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init varchar(254), abc_cmnt varchar(254), abc_edit varchar(31), abc_tag varchar(254));" );
        queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatedt(abe_name varchar(30) NOT NULL, abe_edit varchar(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work varchar(32));" );
        queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatfmt(abf_name varchar(30) NOT NULL, abf_frmt varchar(254), abf_type smallint, abf_cntr integer);" );
        queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatvld(abv_name varchar(30) NOT NULL, abv_vald varchar(254), abv_type smallint, abv_cntr integer, abv_msg varchar(254));" );
        if( pimpl.m_subtype == L"MySQL" )
        {
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcattbl(abt_os tinyint, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254), PRIMARY KEY( abt_tnam, abt_ownr ));" );
            queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name='abcatc_x' AND table_name='abcatcol';" );
            queries2.push_back( L"CREATE UNIQUE INDEX abcatc_x ON abcatcol(abc_tnam ASC, abc_ownr ASC, abc_cnam ASC);" );
            queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name='abcate_x' AND table_name='abcatedt';" );
            queries2.push_back( L"CREATE UNIQUE INDEX abcate_x ON abcatedt(abe_name ASC, abe_seqn ASC);" );
            queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name='abcatf_x' AND table_name='abcatfmt';" );
            queries2.push_back( L"CREATE UNIQUE INDEX abcatf_x ON abcatfmt(abf_name ASC);" );
            queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name='abcatt_x' AND table_name='abcattbl';" );
            queries2.push_back( L"CREATE UNIQUE INDEX abcatt_x ON abcattbl(abt_os ASC, abt_tnam ASC, abt_ownr ASC);" );
            queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name='abcatv_x' AND table_name='abcatvld'" );
            queries2.push_back( L"CREATE UNIQUE INDEX abcatv_x ON abcatvld(abv_name ASC);" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '(General)', '(General)', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '0', '0', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '0.00', '0.00', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '#.##0', '#.##0', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '#.##0,00', '#.##0,00', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '$#.##0;|RED|[$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '$#.##0,00;|RED|[$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '0%', '0%', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '0.00%', '0.00%', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( '0.00E+00', '0.00E+00', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'm/d/yy', 'm/d/yy', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'd-mmm', 'd-mmm', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'mmm-yy', 'mmm-yy', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'm-d-yy', 'm-d-yy', 84, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'salary', '$###,##0.00', 81, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ');" );
            queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0');");
            queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '');");
            queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '');");
            queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '');");
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        }
        else
        {
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcattbl(abt_os smallint, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254), PRIMARY KEY( abt_tnam, abt_ownr ));" );
            if( pimpl.m_versionMajor <= 9 && pimpl.m_versionMinor <= 5 )
            {
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM pg_class c, pg_namespace n WHERE n.oid = c.relnamespace AND c.relname = 'abcatc_x' AND n.nspname = 'public' ) THEN CREATE UNIQUE INDEX \"abcatc_x\" ON abcatcol(\"abc_tnam\" ASC, \"abc_ownr\" ASC, \"abc_cnam\" ASC); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM pg_class c, pg_namespace n WHERE n.oid = c.relnamespace AND c.relname = 'abcate_x' AND n.nspname = 'public' ) THEN CREATE UNIQUE INDEX \"abcate_x\" ON abcatedt(\"abe_name\" ASC, \"abe_seqn\" ASC); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM pg_class c, pg_namespace n WHERE n.oid = c.relnamespace AND c.relname = 'abcatf_x' AND n.nspname = 'public' ) THEN CREATE UNIQUE INDEX \"abcatf_x\" ON abcatfmt(\"abf_tnam\" ASC); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM pg_class c, pg_namespace n WHERE n.oid = c.relnamespace AND c.relname = 'abcatt_x' AND n.nspname = 'public' ) THEN CREATE UNIQUE INDEX \"abcatt_x\" ON abcattbl(\"abt_os\" ASC, \"abt_tnam\" ASC, \"abt_ownr\" ASC); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM pg_class c, pg_namespace n WHERE n.oid = c.relnamespace AND c.relname = 'abcatv_x' AND n.nspname = 'public' ) THEN CREATE UNIQUE INDEX \"abcatv_x\" ON abcatvld(\"abv_name\" ASC); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '(General)' ) THEN INSERT INTO abcatfmt VALUES( '(General)', '(General)', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '0' ) THEN INSERT INTO abcatfmt VALUES( '0', '0', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '0.00' ) THEN INSERT INTO abcatfmt VALUES( '0.00', '0.00', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '#.##0' ) THEN INSERT INTO abcatfmt VALUES( '#.##0', '#.##0', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '#.##0,00' ) THEN INSERT INTO abcatfmt VALUES( '#.##0,00', '#.##0,00', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '$#.##0;[$#.##0]' ) THEN INSERT INTO abcatfmt VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 ); END IF; END;;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '$#.##0;|RED|[$#.##0]' ) THEN INSERT INTO abcatfmt VALUES( '$#.##0;|RED|[$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '$#.##0,00;[$#.##0,00]' ) THEN INSERT INTO abcatfmt VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 ); END IF; END;" );
                queries.push_back( L"DO $$ BEGIN IF NOT EXISTS( SELECT 1 FROM abcatfmt WHERE abf_name = '$#.##0,00;|RED|[$#.##0,00]' ) THEN INSERT INTO abcatfmt VALUES( '$#.##0,00;|RED|[$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 ); END IF; END;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0%', '0%', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00%', '0.00%', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00E+00', '0.00E+00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm/d/yy', 'm/d/yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm', 'd-mmm', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mmm-yy', 'mmm-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm-d-yy', 'm-d-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'salary', '$###,##0.00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ') ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatedt VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( '#####', '#####', 90, 1, 1, 32, '10' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
            }
            else
            {
                queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatc_x ON abcatcol( abc_tnam, abc_ownr, abc_cnam );" );
                queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcate_x ON abcatedt( abe_name, abe_seqn );" );
                queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatf_x ON abcatfmt( abf_name );" );
                queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatt_x ON abcattbl( abt_os, abt_tnam, abt_ownr );" );
                queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatv_x ON abcatvld( abv_name );" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '(General)', '(General)', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0', '0', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00', '0.00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '#.##0', '#.##0', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '#.##0,00', '#.##0,00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0;|RED|[$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0,00;|RED|[$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0%', '0%', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00%', '0.00%', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00E+00', '0.00E+00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm/d/yy', 'm/d/yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm', 'd-mmm', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mmm-yy', 'mmm-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm-d-yy', 'm-d-yy', 84, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'salary', '$###,##0.00', 81, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ') ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatvld VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '') ON CONFLICT DO NOTHING;");
                queries.push_back( L"INSERT INTO abcatedt VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( '#####', '#####', 90, 1, 1, 32, '10' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
                queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' ) ON CONFLICT DO NOTHING;" );
            }
        }
    }
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
    {
        queries.push_back( L"IF NOT EXISTS(SELECT 1 FROM sysobjects WHERE name = 'abcatcol' AND type = 'U') EXECUTE(\"CREATE TABLE abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254))\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT 1 FROM sysobjects WHERE name = 'abcatedt' AND type = 'U') EXECUTE(\"CREATE TABLE abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32))\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT 1 FROM sysobjects WHERE name = 'abcatfmt' AND type = 'U') EXECUTE(\"CREATE TABLE abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer)\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT 1 FROM sysobjects WHERE name = 'abcattbl' AND type = 'U') EXECUTE(\"CREATE TABLE abcattbl(abt_os integer, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254))\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT 1 FROM sysobjects WHERE name = 'abcatvld' AND type = 'U') EXECUTE(\"CREATE TABLE abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254))\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT o.name, i.name FROM sysobjects o, sysindexes i WHERE o.id = i.id AND o.name = 'abcatcol' AND i.name = 'abcatc_x') EXECUTE(\"CREATE UNIQUE INDEX abcatc_x ON abcatcol(abc_tnam ASC, abc_ownr ASC, abc_cnam ASC) WITH IGNORE_DUP_KEY\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT o.name, i.name FROM sysobjects o, sysindexes i WHERE o.id = i.id AND o.name = 'abcatedt' AND i.name = 'abcate_x') EXECUTE(\"CREATE UNIQUE INDEX abcate_x ON abcatedt(abe_name ASC, abe_seqn ASC) WITH IGNORE_DUP_KEY\")");
        queries.push_back( L"IF NOT EXISTS(SELECT o.name, i.name FROM sysobjects o, sysindexes i WHERE o.id = i.id AND o.name = 'abcatfmt' AND i.name = 'abcatf_x') EXECUTE(\"CREATE UNIQUE INDEX abcatf_x ON abcatfmt( abf_name ASC ) WITH IGNORE_DUP_KEY\")");
        queries.push_back( L"IF NOT EXISTS(SELECT o.name, i.name FROM sysobjects o, sysindexes i WHERE o.id = i.id AND o.name = 'abcattbl' AND i.name = 'abcatt_x') EXECUTE(\"CREATE UNIQUE INDEX abcatt_x ON abcattbl(abt_tnam ASC, abt_ownr ASC) WITH IGNORE_DUP_KEY\")" );
        queries.push_back( L"IF NOT EXISTS(SELECT o.name, i.name FROM sysobjects o, sysindexes i WHERE o.id = i.id AND o.name = 'abcatvld' AND i.name = 'abcatv_x') EXECUTE(\"CREATE UNIQUE INDEX abcatv_x ON abcatvld( abv_name ) WITH IGNORE_DUP_KEY\")" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatedt VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '(General)', '(General)', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '0', '0', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00', '0.00', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '#.##0', '#.##0', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '#.##0,00', '#.##0,00', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0;[RED][$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '$#.##0,00;[RED][$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '0%', '0%', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00%', '0.00%', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( '0.00E+00', '0.00E+00', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm/d/yy', 'm/d/yy', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'd-mmm', 'd-mmm', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mmm-yy', 'mmm-yy', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'm-d-yy', 'm-d-yy', 84, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'salary', '$###,##0.00', 81, 0 );" );
        queries.push_back( L"INSERT INTO abcatfmt VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 );" );
        queries.push_back( L"INSERT INTO abcatvld VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ');" );
        queries.push_back( L"INSERT INTO abcatvld VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0');");
        queries.push_back( L"INSERT INTO abcatvld VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '');");
        queries.push_back( L"INSERT INTO abcatvld VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '');");
        queries.push_back( L"INSERT INTO abcatvld VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '');");
    }
    if( pimpl.m_subtype == L"Sybase SQL Anywhere" || pimpl.m_subtype == L"SQL Anywhere" )
    {
        if( pimpl.m_versionMajor >= 12 )
        {
            // According to the Sybase (SAP) documentation "IF NOT EXIST" is supported from version 12 up.
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatcol(abc_name char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254), PRIMARY KEY( abc_tnam, abc_ownr, abc_cnam ))" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32), PRIMARY KEY( abe_name, abe_seqn ))" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer, PRIMARY KEY( abf_name ))" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcattbl(abt_os integer NOT NULL, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254), PRIMARY KEY( abt_tnam, abt_ownr ))" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254), PRIMARY KEY( abv_name ))" );
            queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatc_x ON abcatcol(abc_name ASC, abc_ownr ASC, abc_cnam ASC);" );
            queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcate_x ON abcatedt(abe_name ASC, abe_seqn ASC);" );
            queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatf_x ON abcatfmt(abf_name ASC);" );
            queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatt_x ON abcattbl(abt_os ASC, abt_tnam ASC, abt_ownr ASC);" );
            queries.push_back( L"CREATE UNIQUE INDEX IF NOT EXISTS abcatv_x ON abcatvld(abv_name ASC);" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatedt ON EXISTING SKIP VALUES( 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '(General)', '(General)', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '0', '0', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '0.00', '0.00', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '#.##0', '#.##0', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '#.##0,00', '#.##0,00', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP  VALUES( '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '$#.##0;[RED][$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '$#.##0,00;[RED][$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '0%', '0%', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '0.00%', '0.00%', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( '0.00E+00', '0.00E+00', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'm/d/yy', 'm/d/yy', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'd-mmm-yy', 'd-mmm-yy', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'd-mmm', 'd-mmm', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'mmm-yy', 'mmm-yy', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'h:mm:ss', 'h:mm:ss', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'm-d-yy', 'm-d-yy', 84, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'soc_sec_number', '@@@-@@-@@@@', 80, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'salary', '$###,##0.00', 81, 0 );" );
            queries.push_back( L"INSERT INTO abcatfmt ON EXISTING SKIP VALUES( 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 );" );
            queries.push_back( L"INSERT INTO abcatvld ON EXISTING SKIP VALUES( 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ');" );
            queries.push_back( L"INSERT INTO abcatvld ON EXISTING SKIP VALUES( 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0');");
            queries.push_back( L"INSERT INTO abcatvld ON EXISTING SKIP VALUES( 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '');");
            queries.push_back( L"INSERT INTO abcatvld ON EXISTING SKIP VALUES( 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '');");
            queries.push_back( L"INSERT INTO abcatvld ON EXISTING SKIP VALUES( 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '');");
        }
        else
        {
            queries.push_back( L"SELECT 1 FROM dbo.sysobjects WHERE name = 'abcatcol'" );
            queries.push_back( L"CREATE TABLE abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254), PRIMARY KEY( abc_tnam, abc_ownr, abc_cnam ))" );
            queries.push_back( L"SELECT 1 FROM dbo.sysobjects WHERE name = 'abcatedt'" );
            queries.push_back( L"CREATE TABLE abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32), PRIMARY KEY( abe_name, abe_seqn ))" );
            queries.push_back( L"SELECT 1 FROM dbo.sysobjects WHERE name = 'abcatfmt'" );
            queries.push_back( L"CREATE TABLE abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer, PRIMARY KEY( abf_name ))" );
            queries.push_back( L"SELECT 1 FROM dbo.sysobjects WHERE name = 'abcattbl'" );
            queries.push_back( L"CREATE TABLE abcattbl(abt_os integer, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fstr integer, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fstr integer, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fstr integer, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254), PRIMARY KEY( abt_tnam, abt_ownr ))" );
            queries.push_back( L"SELECT 1 FROM dbo.sysobjects WHERE name = 'abcatvld'" );
            queries.push_back( L"CREATE TABLE abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254), PRIMARY KEY( abv_name ))" );
            queries.push_back( L"SELECT 1 FROM sysindex i, systable t WHERE i.table_id = t.table_id AND i.index_name = 'abcatc_x' AND t.table_name = 'abcatcol';" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatc_x ON abcatcol( abc_tnam ASC, abc_ownr ASC, abc_cnam ASC );" );
            queries.push_back( L"SELECT 1 FROM sysindex i, systable t WHERE i.table_id = t.table_id AND i.index_name = 'abcate_x' AND t.table_name = 'abcatedt';" );
            queries.push_back( L"CREATE UNIQUE INDEX abcate_x ON abcatedt( abe_name ASC, abe_seqn ASC );" );
            queries.push_back( L"SELECT 1 FROM sysindex i, systable t WHERE i.table_id = t.table_id AND i.index_name = 'abcatf_x' AND t.table_name = 'abcatfmt';" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatf_x ON abcatfmt( abf_name ASC );" );
            queries.push_back( L"SELECT 1 FROM sysindex i, systable t WHERE i.table_id = t.table_id AND t.table_name = 'abcattbl' AND i.index_name = 'abcatt_x';" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatt_x ON abcattbl( abt_os ASC, abt_tnam ASC, abt_ownr ASC );" );
            queries.push_back( L"SELECT 1 FROM sysindex i, systable t WHERE i.table_id = t.table_id AND t.table_name = 'abcatvld' AND i.index_name = 'abcatv_x';" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatv_x ON abcatvld( abv_name ASC );" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT '###-##-####', '###-##-####', 90, 1, 1, 32, '00' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = '###-##-####' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT '###,###.00', '###,###.00', 90, 1, 1, 32, '10' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = '###,###.00' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT '#####', '#####', 90, 1, 1, 32, '10' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = '#####' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'BenefitsCheckBox' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'BenefitsCheckBox' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'BenefitsCheckBox' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', '0', 87, 3, 1, -201326590, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'White', 87, 3, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'White', 87, 3, 3, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Black', 87, 3, 4, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 4);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Black', 87, 3, 5, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 5);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Purple', 87, 3, 6, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 6);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Purple', 87, 3, 7, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 7);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Orange', 87, 3, 8, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 8);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Orange', 87, 3, 9, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 9);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Green', 87, 3, 10, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 10);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Green', 87, 3, 11, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 11);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Blue', 87, 3, 12, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 12);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Blue', 87, 3, 13, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 13);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Yellow', 87, 3, 14, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 14);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Yellow', 87, 3, 15, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 15);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Red', 87, 3, 16, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 16);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Color List', 'Red', 87, 3, 17, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Color List' AND abe_seqn = 17);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Customers' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Customers', 'id', 88, 2, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Customers' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Customers', 'id', 88, 2, 3, 0, '400' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Customers' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Day Care' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Day Care', 'Y', 85, 4, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Day Care' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Day Care', 'N', 85, 4, 3, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Day Care' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MM/YY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MM/YY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MM/YY HH:MM:SS:FFFFFF' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MM/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MM/YYYY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MM/YYYY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MMM/YY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DD/MMM/YY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DDD/YY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DDD/YY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DDD/YYYY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'DDD/YYYY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Department List' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Department List', 'dept_id', 88, 10, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Department List' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Department List', 'dept_d', 88, 10, 3, 0, '300' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Department List' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Dollars with cents' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', '1', 86, 3, 1, 1073741832, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'Active', 86, 3, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'A', 86, 3, 3, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 4);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'T', 86, 3, 5, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 5);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 6);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Employee Status', 'L', 86, 3, 7, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employee Status' AND abe_seqn = 7);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employees' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'employees', 'emp_id', 88, 3, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employees' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'employees', 'emp_id', 88, 3, 3, 0, '400' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Employees' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Financial Codes' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Financial Codes', 'code', 88, 3, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Financial Codes' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Financial Codes', 'code', 88, 3, 3, 0, '700' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Financial Codes' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Health Insurance' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Health Insurance', 'Y', 85, 3, 2, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Health Insurance' AND abe_seqn = 2);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'Health Insurance', 'N', 85, 3, 3, 0, NULL FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'Health Insurance' AND abe_seqn = 3);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'HH:MM:SS:FFF', 'HH:MM:SS:FFF', 90, 1, 1, 32, '30' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'HH:MM:SS:FFF' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'HH:MM:SS:FFFFFF', 'HH:MM:SS:FFFFFF', 90, 1, 1, 32, '30' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'HH:MM:SS:FFFFFF' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'JJJ/YY', 'JJJ/YY', 90, 1, 1, 32, '20' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'JJJ/YY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'JJJ/YY HH:MM:SS', 'JJJ/YY HH:MM:SS', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'JJJ/YY HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'JJJ/YYYY', 'JJJ/YYYY', 90, 1, 1, 32, '40' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'JJJ/YYYY' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatedt(abe_name, abe_edit, abe_type, abe_cntr, abe_seqn, abe_flag, abe_work) SELECT 'HH:MM:SS', 'HH:MM:SS', 90, 1, 1, 32, '30' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatedt WHERE abe_name = 'HH:MM:SS' AND abe_seqn = 1);" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '(General)', '(General)', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '(General)');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '0', '0', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '0');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '0.00', '0.00', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '0.00');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '#.##0', '#.##0', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '#.##0');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '#.##0,00', '#.##0,00', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '#.##0.00');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '$#.##0;[$#.##0]', '$#.##0;[$#.##0]', 81, 0  FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '$#.##0[$#.##0]');');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '$#.##0;[RED][$#.##0]', '$#.##0;|RED|[$#.##0]', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '')");
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '$#.##0,00;[$#.##0,00]', '$#.##0,00;[$#.##0,00]', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '$#.##0,00;[RED][$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '0%', '0%', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '0.00%', '0.00%', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT '0.00E+00', '0.00E+00', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'm/d/yy', 'm/d/yy', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'd-mmm-yy', 'd-mmm-yy', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'd-mmm', 'd-mmm', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'mmm-yy', 'mmm-yy', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'h:mm AM/PM', 'h:mm AM/PM', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'h:mm:ss AM/PM', 'h:mm:ss AM/PM', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'h:mm:ss', 'h:mm:ss', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'Phone_format', '(@@@)) @@@-@@@@', 80, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'm-d-yy', 'm-d-yy', 84, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'soc_sec_number', '@@@-@@-@@@@', 80, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'mm/dd/yyyy', 'mm/dd/yyyy', 82, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'salary', '$###,##0.00', 81, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatfmt SELECT 'mm-dd-yyyy', 'mm-dd-yyyy', 82, 0 FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatfmt WHERE abf_name = '');" );
            queries2.push_back( L"INSERT INTO abcatvld SELECT 'Multiple_of_100', 'CHECK( mod( @column, 100 ) = 0 )', 81, 3, 'The department number must be ' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatvld WHERE abv_name = '');" );
            queries2.push_back( L"INSERT INTO abcatvld SELECT 'Positive_number', 'CHECK( @column > 0 )', 81, 6, 'Sorry! The value must be greater than 0' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatvld WHERE abv_name = '');");
            queries2.push_back( L"INSERT INTO abcatvld SELECT 'Y_or_N', 'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatvld WHERE abv_name = '');");
            queries2.push_back( L"INSERT INTO abcatvld SELECT 'must_be_number', 'CHECK( isNumer( @column )', 80, 0, '' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatvld WHERE abv_name = '');");
            queries2.push_back( L"INSERT INTO abcatvld SELECT 'valid status', 'CHECK( @status == \"ALT\" )', 80, 3, '' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcatvld WHERE abv_name = '');");
        }
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        if( pimpl.m_versionMajor >= 23 )
        {
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254));" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatc_x ON abcatcol(abc_tnam, abc_ownr, abc_cnam);" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32));" );
            queries.push_back( L"CREATE UNIQUE INDEX abcate_x ON abcatedt(abe_name, abe_seqn);" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer);" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatf_x ON abcatfmt(abf_name);" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcattbl(abt_os integer, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254));" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatt_x ON abcattbl(abt_os, abt_tnam, abt_ownr);" );
            queries.push_back( L"CREATE TABLE IF NOT EXISTS abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254));" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatv_x ON abcatvld(abv_name);" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT '###-##-####'              AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT '###,###.00'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT '#####'                    AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  4 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  5 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  6 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  7 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  8 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  9 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 10 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 11 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 12 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 13 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 14 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 15 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 16 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 17 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY HH:MM:SS'        AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY HH:MM:SS:FFFFFF' AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/NN/YYYY'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/NN/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YYYY HH:MM:SS'      AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MMM/YY'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MMM/YY HH:MM:SS'       AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YY'                   AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YY HH:MM:SS'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YYYY'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YYYY HH:MM:SS'        AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Dollars with cents'       AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  4 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  5 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  6 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  7 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '(General)'                  AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '(General)',                  '(General)',                  81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0'                          AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0',                          '0',                          81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00'                       AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00',                       '0.00',                       81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '#.##0'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '#.##0',                      '#.##0',                      81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '#.##0,00'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '#.##0,00',                   '#.##0,00',                   81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0;[$#.##0]'            AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0;[$#.##0]',            '$#.##0;[$#.##0]',            81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0;|RED|[$#.##0]'       AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0;|RED|[$#.##0]',       '$#.##0;|RED|[$#.##0]',       81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0,00;[$#.##0,00]'      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0,00;[$#.##0,00]',      '$#.##0,00;[$#.##0,00]',      81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0,00;|RED|[$#.##0,00]' AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0,00;|RED|[$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0%'                         AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0%',                         '0%',                         81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00%'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00%',                      '0.00%',                      81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00E+00'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00E+00',                   '0.00E+00',                   81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'm/d/yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'm/d/yy',                     'm/d/yy',                     84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'd-mmm-yy'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'd-mmm-yy',                   'd-mmm-yy',                   84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'd-mmm'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'd-mmm',                      'd-mmm',                      84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mmm-yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mmm-yy',                     'mmm-yy',                     84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm AM/PM'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm AM/PM',                 'h:mm AM/PM',                 84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm:ss AM/PM'              AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm:ss AM/PM',              'h:mm:ss AM/PM',              84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm:ss'                    AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm:ss',                    'h:mm:ss',                    84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'Phone_format'               AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Phone_format',               '(@@@)) @@@-@@@@',            80, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'm-d-yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'm-d-yy',                     'm-d-yy',                     84, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'soc_sec_number'             AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'soc_sec_number',             '@@@-@@-@@@@',                80, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mm/dd/yyyy'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mm/dd/yyyy',                 'mm/dd/yyyy',                 82, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'salary'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'salary',                     '$###,##0.00',                81, 0 );" );
            queries.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mm-dd-yyyy'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mm-dd-yyyy',                 'mm-dd-yyyy',                 82, 0 );" );
            queries.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Multple_of_100'             AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Multple_of_100',  'CHECK( mod( @column, 100 ) = 0 )',                 81, 3, 'The department number must be ' );" );
            queries.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Positive_number'            AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Positive_number', 'CHECK( @column > 0 )',                             81, 6, 'Sorry! The value must be greater than 0' );" );
            queries.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Y_or_N'                     AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Y_or_N',          'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '' );" );
            queries.push_back( L"MERGE INTO abcatvld t USING (SELECT 'must_be_number'              AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'must_be_numer',   'CHECK( isNumer( @column )',                        80, 0, '' );" );
            queries.push_back( L"MERGE INTO abcatvld t USING (SELECT 'valid status'               AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'valid status',    'CHECK( @status == \"ALT*\" )',                     80, 3, '' );" );
        }
        else
        {
            queries.push_back( L"SELECT 1 FROM all_objects WHERE object_name = UPPER( 'abcatcol' )" );
            queries.push_back( L"CREATE TABLE abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254));" );
            queries.push_back( L"SELECT 1 FROM dba_indexes WHERE table_name = UPPER( 'abcatcol' ) AND index_name = UPPER( 'abcatc_x' );" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatc_x ON abcatcol(abc_tnam, abc_ownr, abc_cnam);" );
            queries.push_back( L"SELECT 1 FROM all_objects WHERE object_name = UPPER( 'abcatedt' )" );
            queries.push_back( L"CREATE TABLE abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32));" );
            queries.push_back( L"SELECT 1 FROM all_indexes WHERE table_name = UPPER( 'abcatedt' ) AND index_name = UPPER( 'abcate_x' );" );
            queries.push_back( L"CREATE UNIQUE INDEX abcate_x ON abcatedt(abe_name, abe_seqn);" );
            queries.push_back( L"SELECT 1 FROM all_objects WHERE object_name = UPPER( 'abcatfmt' )" );
            queries.push_back( L"CREATE TABLE abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer);" );
            queries.push_back( L"SELECT 1 FROM all_indexes WHERE table_name = UPPER( 'abcatfmt' ) AND index_name = UPPER( 'abcatf_x' );" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatf_x ON abcatfmt(abf_name);" );
            queries.push_back( L"SELECT 1 FROM all_objects WHERE object_name = UPPER( 'abcattbl' )" );
            queries.push_back( L"CREATE TABLE abcattbl(abt_os integer, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl char(1), abd_fstr smallint, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl char(1), abh_fstr smallint, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl char(1), abl_fstr smallint, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254));" );
            queries.push_back( L"SELECT 1 FROM all_indexes WHERE table_name = UPPER( 'abcattbl' ) AND index_name = UPPER( 'abcattbl_tnam_ownr' );" );
            queries.push_back( L"CREATE UNIQUE INDEX abcattbl_tnam_ownr ON abcattbl(abt_os, abt_tnam, abt_ownr);" );
            queries.push_back( L"SELECT 1 FROM all_objects WHERE object_name = UPPER( 'abcatvld' )" );
            queries.push_back( L"CREATE TABLE abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254));" );
            queries.push_back( L"SELECT 1 FROM all_indexes WHERE table_name = UPPER( 'abcatvld' ) AND index_name = UPPER( 'abcatv_x' );" );
            queries.push_back( L"CREATE UNIQUE INDEX abcatv_x ON abcatvld(abv_name);" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT '###-##-####'              AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '###-##-####', '###-##-####', 90, 1, 1, 32, '00' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT '###,###.00'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '###,###.00', '###,###.00', 90, 1, 1, 32, '10' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT '#####'                    AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( '#####', '#####', 90, 1, 1, 32, '10' );" );
            queries.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', NULL, 85, 4, 1, 536870916, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', 'Y', 85, 4, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'BenefitsCheckBox'         AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'BenefitsCheckBox', 'N', 85, 4, 3, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', '0', 87, 3, 1, -201326590, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'White', 87, 3, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'White', 87, 3, 3, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  4 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Black', 87, 3, 4, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  5 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Black', 87, 3, 5, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  6 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Purple', 87, 3, 6, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  7 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Purple', 87, 3, 7, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  8 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Orange', 87, 3, 8, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name,  9 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Orange', 87, 3, 9, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 10 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Green', 87, 3, 10, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 11 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Green', 87, 3, 11, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 12 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Blue', 87, 3, 12, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 13 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Blue', 87, 3, 13, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 14 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Yellow', 87, 3, 14, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 15 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Yellow', 87, 3, 15, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 16 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Red', 87, 3, 16, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Color List'               AS abe_name, 17 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Color List', 'Red', 87, 3, 17, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'd_dddw_cust', 88, 2, 1, 536870928, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'id', 88, 2, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Customers'                AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Customers', 'id', 88, 2, 3, 0, '400' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'Day Care', 85, 4, 1, 536870916, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'Y', 85, 4, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Day Care'                 AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Day Care', 'N', 85, 4, 3, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY', 'DD/MM/YY', 90, 1, 1, 32, '20' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY HH:MM:SS'        AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY HH:MM:SS', 'DD/MM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YY HH:MM:SS:FFFFFF' AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YY HH:MM:SS:FFFFFF', 'DD/MM/YY HH:MM:SS:FFFFFF', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/NN/YYYY'               AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/NN/YYYY', 'DD/MM/YYYY', 90, 1, 1, 32, '20' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MM/YYYY HH:MM:SS'      AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MM/YYYY HH:MM:SS', 'DD/MM/YY HH::MM:SS', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MMM/YY'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MMM/YY', 'DD/MMM/YY', 90, 1, 1, 32, '20' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DD/MMM/YY HH:MM:SS'       AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DD/MMM/YY HH:MM:SS', 'DD/MMM/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YY'                   AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YY', 'DDD/YY', 90, 1, 1, 32, '20' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YY HH:MM:SS'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YY HH:MM:SS', 'DDD/YY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YYYY'                 AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YYYY', 'DDD/YYYY', 90, 1, 1, 32, '20' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'DDD/YYYY HH:MM:SS'        AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'DDD/YYYY HH:MM:SS', 'DDD/YYYY HH:MM:SS', 90, 1, 1, 32, '40' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'd_dddw_dept', 88, 10, 1, 536870928, '0' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'dept_id', 88, 10, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Department List'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Department List', 'dept_d', 88, 10, 3, 0, '300' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Dollars with cents'       AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Dollars with cents', '$###,###,###.00', 90, 2, 1, 32, '00' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', '1', 86, 3, 1, 1073741832, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'Active', 86, 3, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'A', 86, 3, 3, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  4 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'Terminated', 86, 3, 4, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  5 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'T', 86, 3, 5, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  6 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'On Leave', 86, 3, 6, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Employee Status'          AS abe_name,  7 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Employee Status', 'L', 86, 3, 7, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'd_dddw_sales_reps', 88, 3, 1, 536870928, '0' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'emp_id', 88, 3, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'employees'                AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'employees', 'emp_id', 88, 3, 3, 0, '400' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'd_dddw_fin_code', 88, 3, 1, 536870928, '0' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'code', 88, 3, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Financial Codes'          AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Financial Codes', 'code', 88, 3, 3, 0, '700' );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  1 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'health insurance', 85, 3, 1, 536870928, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  2 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'Y', 85, 3, 2, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatedt t USING (SELECT 'Health Insurance'         AS abe_name,  3 AS abe_seqn FROM DUAL) s ON( t.abe_name = s.abe_name AND s.abe_seqn = t.abe_seqn ) WHEN NOT MATCHED THEN INSERT VALUES( 'Health Insurance', 'N', 85, 3, 3, 0, NULL );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '(General)'                  AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '(General)',                  '(General)',                  81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0'                          AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0',                          '0',                          81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00'                       AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00',                       '0.00',                       81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '#.##0'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '#.##0',                      '#.##0',                      81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '#.##0,00'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '#.##0,00',                   '#.##0,00',                   81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0;[$#.##0]'            AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0;[$#.##0]',            '$#.##0;[$#.##0]',            81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0;|RED|[$#.##0]'       AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0;|RED|[$#.##0]',       '$#.##0;|RED|[$#.##0]',       81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0,00;[$#.##0,00]'      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0,00;[$#.##0,00]',      '$#.##0,00;[$#.##0,00]',      81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '$#.##0,00;|RED|[$#.##0,00]' AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '$#.##0,00;|RED|[$#.##0,00]', '$#.##0,00;|RED|[$#.##0,00]', 81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0%'                         AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0%',                         '0%',                         81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00%'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00%',                      '0.00%',                      81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT '0.00E+00'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( '0.00E+00',                   '0.00E+00',                   81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'm/d/yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'm/d/yy',                     'm/d/yy',                     84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'd-mmm-yy'                   AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'd-mmm-yy',                   'd-mmm-yy',                   84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'd-mmm'                      AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'd-mmm',                      'd-mmm',                      84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mmm-yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mmm-yy',                     'mmm-yy',                     84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm AM/PM'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm AM/PM',                 'h:mm AM/PM',                 84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm:ss AM/PM'              AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm:ss AM/PM',              'h:mm:ss AM/PM',              84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'h:mm:ss'                    AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'h:mm:ss',                    'h:mm:ss',                    84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'Phone_format'               AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Phone_format',               '(@@@)) @@@-@@@@',            80, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'm-d-yy'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'm-d-yy',                     'm-d-yy',                     84, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'soc_sec_number'             AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'soc_sec_number',             '@@@-@@-@@@@',                80, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mm/dd/yyyy'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mm/dd/yyyy',                 'mm/dd/yyyy',                 82, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'salary'                     AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'salary',                     '$###,##0.00',                81, 0 );" );
            queries2.push_back( L"MERGE INTO abcatfmt t USING (SELECT 'mm-dd-yyyy'                 AS abf_name FROM DUAL) s ON(t.abf_name = s.abf_name) WHEN NOT MATCHED THEN INSERT VALUES( 'mm-dd-yyyy',                 'mm-dd-yyyy',                 82, 0 );" );
            queries2.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Multple_of_100'             AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Multple_of_100',  'CHECK( mod( @column, 100 ) = 0 )',                 81, 3, 'The department number must be ' );" );
            queries2.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Positive_number'            AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Positive_number', 'CHECK( @column > 0 )',                             81, 6, 'Sorry! The value must be greater than 0' );" );
            queries2.push_back( L"MERGE INTO abcatvld t USING (SELECT 'Y_or_N'                     AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'Y_or_N',          'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )', 81, 6, '' );" );
            queries2.push_back( L"MERGE INTO abcatvld t USING (SELECT 'must_be_number'              AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'must_be_numer',   'CHECK( isNumer( @column )',                        80, 0, '' );" );
            queries2.push_back( L"MERGE INTO abcatvld t USING (SELECT 'valid status'               AS abv_name FROM DUAL) s ON(t.abv_name = s.abv_name) WHEN NOT MATCHED THEN INSERT VALUES( 'valid status',    'CHECK( @status == \"ALT*\" )',                     80, 3, '' );" );
        }
    }
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[25] );
        memset( qry.get(), '\0', 25 );
        uc_to_str_cpy( qry.get(), L"BEGIN" );
        if( pimpl.m_subtype == L"Microsoft SQL Server" || pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" || pimpl.m_subtype == L"Sybase SQL Anywhere" || pimpl.m_subtype == L"SQL Anywhere" )
            uc_to_str_cpy( qry.get(), L" TRANSACTION" );
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( !result )
        {
            if( pimpl.m_subtype == L"Microsoft SQL Server" ||
                pimpl.m_subtype == L"MySQL" ||
                pimpl.m_subtype == L"PostgreSQL" ||
                pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" ||
                ( pimpl.m_subtype == L"Oracle" && pimpl.m_versionMajor >= 23 ) ||
                ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor >= 12 ) ||
                ( pimpl.m_subtype == L"SQL Anywhere" && pimpl.m_versionMajor ) )
            {
                for( std::vector<std::wstring>::iterator it = queries.begin(); it < queries.end(); ++it )
                {
                    qry.reset( new SQLWCHAR[(*it).length() + 2] );
                    memset( qry.get(), '\0', (*it).length() + 2 );
                    uc_to_str_cpy( qry.get(), (*it) );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                        result = 1;
                        break;
                    }
                }
                auto i = 1;
                for( std::vector<std::wstring>::iterator it = queries2.begin(); it < queries2.end(); ++it )
                {
                    qry.reset( new SQLWCHAR[(*it).length() + 2] );
                    memset( qry.get(), '\0', (*it).length() + 2 );
                    uc_to_str_cpy( qry.get(), (*it) );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( i % 2 != 0 )
                    {
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                            result = 1;
                            break;
                        }
                        else if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            ret = SQLFetch( m_hstmt );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR );
                                result = 1;
                                break;
                            }
                            else if( ret == SQL_NO_DATA )
                            {
                                i++;
                            }
                            else
                            {
                                ++it;
                                i += 2;
                            }
                        }
                        else
                        {
                            ++it;
                        }
                        ret = SQLCloseCursor( m_hstmt );
                        continue;
                    }
                    else
                    {
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        else
                            i++;
                    }
                }
                for( std::vector<std::wstring>::iterator it = queries3.begin(); it < queries3.end(); ++it )
                {
                    qry.reset( new SQLWCHAR[(*it).length() + 2] );
                    memset( qry.get(), '\0', (*it).length() + 2 );
                    uc_to_str_cpy( qry.get(), (*it) );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                        result = 1;
                        break;
                    }
                }
            }
            else
            {
                int i = 1;
                for( std::vector<std::wstring>::iterator it = queries.begin(); it < queries.end(); ++it )
                {
                    qry.reset( new SQLWCHAR[(*it).length() + 2] );
                    memset( qry.get(), '\0', (*it).length() + 2 );
                    uc_to_str_cpy( qry.get(), (*it) );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( i % 2 != 0 )
                    {
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        else if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            ret = SQLFetch( m_hstmt );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR );
                                result = 1;
                                break;
                            }
                            else if( ret == SQL_NO_DATA )
                            {
                                i++;
                            }
                            else
                            {
                                ++it;
                                i += 2;
                            }
                        }
                        else
                        {
                            ++it;
                        }
                        ret = SQLCloseCursor( m_hstmt );
                        continue;
                    }
                    else
                    {
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        else
                            i++;
                    }
                }
                for( std::vector<std::wstring>::iterator it = queries2.begin(); it < queries2.end(); ++it )
                {
                    qry.reset( new SQLWCHAR[(*it).length() + 2] );
                    memset( qry.get(), '\0', (*it).length() + 2 );
                    uc_to_str_cpy( qry.get(), (*it) );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                        break;
                    }
                }
            }
        }
        if( !result )
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
        else
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    if( !result )
        result = GetTableListFromDb( errorMsg );
    else
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    return result;
}

int ODBCDatabase::ServerConnect(std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg)
{
    SQLWCHAR *qry = nullptr, *dbName = nullptr;
    SQLSMALLINT nameBufLength, dataTypePtr, decimalDigitsPtr, isNullable;
    SQLULEN columnSizePtr = 0;
    SQLLEN cbDatabaseName;
    std::wstring query;
    int result = 0;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query = L"SELECT name AS Database FROM master.dbo.sysdatabases;";
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query = L"SELECT name FROM sp_helpdb";
    if( pimpl.m_subtype == L"MySQL"  )
        query = L"SELECT schema_name AS Database FROM information_schema.schemata;";
    if( pimpl.m_subtype == L"PostgreSQL" )
        query = L"SELECT datname AS Database FROM pg_database;";
    qry = new SQLWCHAR[query.length() + 2];
    memset( qry, '\0', query.length() + 2 );
    uc_to_str_cpy( qry, query );
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLDescribeCol( m_hstmt, 1, NULL, 0, &nameBufLength, &dataTypePtr, &columnSizePtr, &decimalDigitsPtr, &isNullable );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        dbName = new SQLWCHAR[columnSizePtr + 2];
        ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, dbName, columnSizePtr, &cbDatabaseName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
        {
            std::wstring databaseName;
            str_to_uc_cpy( databaseName, dbName );
            dbList.push_back( databaseName );
            memset( dbName, '\0', columnSizePtr + 2 );
        }
    }
    if( !result )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    m_hstmt = 0;
    delete[] qry;
    qry = nullptr;
    delete[] dbName;
    dbName = nullptr;
    return result;
}

int ODBCDatabase::Disconnect(std::vector<std::wstring> &errorMsg)
{
    std::lock_guard<std::mutex> locker( GetTableVector().my_mutex );
    int result = 0;
    RETCODE ret;
    long connectionAlive;
    SQLINTEGER pcbValue;
    if( !m_isConnected )
    {
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[200] );
                memset( qry1.get(), '\0', 200 );
                uc_to_str_cpy( qry1.get(), L"ALTER DATABASE " + pimpl.m_dbName + L" SET ALLOW_SNAPSHOT_ISOLATION OFF" );
                ret = SQLExecDirect( m_hstmt, qry1.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( pimpl.m_subtype == L"Adaptive Server Enterprise" )
        {
            std::unique_ptr<SQLWCHAR> qry( new SQLWCHAR[200] );
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                memset( qry.get(), '\0', 200 );
                uc_to_str_cpy( qry.get(), L"USE master" );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                memset( qry.get(), '\0', 200 );
                uc_to_str_cpy( qry.get(), L"sp_dboption tempdb, 'ddl in tran', 'false'" );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                memset(  qry.get(), '\0', 200 );
                std::wstring temp = L"sp_dboption " + pimpl.m_dbName;
                temp += L", 'ddl in tran', 'false'";
                uc_to_str_cpy( qry.get(), temp );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                memset(  qry.get(), '\0', 200 );
                uc_to_str_cpy( qry.get(), L"sp_dboption tempdb, 'allow nulls by default', 'false'" );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                memset(  qry.get(), '\0', 200 );
                std::wstring temp = L"sp_dboption " + pimpl.m_dbName;
                temp += L", 'allow nulls by default', 'false'";
                uc_to_str_cpy( qry.get(), temp );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                memset( qry.get(), '\0', 200 );
                std::wstring temp = L"USE " + pimpl.m_dbName;
                uc_to_str_cpy( qry.get(), temp );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
                m_hstmt = 0;
            }
        }
        if( m_hstmt != 0 )
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        ret = SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
        ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
        return 0;
    }
    ret = SQLGetConnectAttr( m_hdbc, SQL_ATTR_CONNECTION_DEAD, (SQLPOINTER) &connectionAlive, 0, &pcbValue );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        if( errorMsg.empty() )
            connectionAlive = SQL_CD_TRUE;
    }
    if( connectionAlive == SQL_CD_FALSE )
        m_isConnected = true;
/*    int count;
    SQLLEN ptr;
    ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    ret = SQLExecDirect( m_hstmt, L"SELECT @@trancount", SQL_NTS );
    ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &count, 0, &ptr );
    ret = SQLFetch( m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }*/
    if( pimpl.m_subtype == L"PostgreSQL" && connectionAlive != SQL_CD_TRUE )
    {
        ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        else
        {
            if( pimpl.m_versionMajor >= 9 && pimpl.m_versionMinor > 3 )
            {
#if 0
                std::wstring query8, query9;
                SQLWCHAR *query = nullptr;
                query9 = L"DROP FUNCTION __watch_schema_changes() CASCADE;";
                query8 = L"DROP EVENT TRIGGER schema_change_notify CASCADE;";
                query = new SQLWCHAR[query8.length() + 2];
                memset( query, '\0', query8.length() + 2 );
                uc_to_str_cpy( query, query8 );
                ret = SQLExecDirect( m_hstmt, query, SQL_NTS );
                delete[] query;
                query = nullptr;
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, 1 );
                    result = 1;
                }
                else
                {
                    query = new SQLWCHAR[query9.length() + 2];
                    memset( query, '\0', query9.length() + 2 );
                    uc_to_str_cpy( query, query9 );
                    ret = SQLExecDirect( m_hstmt, query, SQL_NTS );
                    delete[] query;
                    query = nullptr;
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, 1 );
                        result = 1;
                    }
                }
#endif
            }
        }
    }
    if( m_hstmt != 0 )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS )
        {
            GetErrorMessage( errorMsg, 2 );
            result = 1;
        }
        else
            m_hstmt = 0;
    }
    if( m_hdbc != 0 )
    {
        if( m_isConnected )
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            if( ret != SQL_SUCCESS )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
            if( !result )
            {
                ret = SQLDisconnect( m_hdbc );
                if( ret != SQL_SUCCESS )
                {
                    GetErrorMessage( errorMsg, CONN_ERROR );
                    result = 1;
                }
            }
        }
        ret = SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
        if( ret != SQL_SUCCESS )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        else
            m_hdbc = 0;
    }
    if( m_env != 0 )
    {
        ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
        if( ret != SQL_SUCCESS )
        {
            GetErrorMessage( errorMsg, ENV_ERROR );
            result = 1;
        }
        else
            m_env = 0;
    }
    for( std::map<std::wstring, std::vector<DatabaseTable *> >::iterator it = pimpl.m_tables.begin(); it != pimpl.m_tables.end(); it++ )
    {
        std::vector<DatabaseTable *> tableVec = (*it).second;
        for( std::vector<DatabaseTable *>::iterator it1 = tableVec.begin(); it1 < tableVec.end(); it1++ )
        {
            delete (*it1);
            (*it1) = nullptr;
        }
        (*it).second.clear();
    }
    delete odbc_pimpl;
    odbc_pimpl = nullptr;
    delete[] m_connectString;
    m_connectString = nullptr;
    return result;
}

int ODBCDatabase::GetTableListFromDb(std::vector<std::wstring> &errorMsg)
{
    SQLHSTMT statement = 0;
    short osid = 0;
    auto ret = SQL_SUCCESS;
    SQLLEN cbParam[6] = {SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS};
    int result = 0, bufferSize = 1024, count = 0;
    std::vector<TableField *> fields;
    std::wstring schema, table, cat;
    std::vector<std::wstring> indexes;
    std::map<int,std::vector<FKField *> > foreign_keys;
    if( m_osId & ( 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 ) ) // Windows
    {
        osid = WINDOWS;
    }
    else if( m_osId & ( 1 << 0 | 1 << 1 ) ) // Mac
    {
        osid = OSX;
    }
    else // *nix
    {
#ifdef __DBGTK__
        osid = GTK;
#elif __DBQT__
        osid = QT;
#endif // __DBGTK__
    }
    std::wstring qry2;
    if( pimpl.m_subtype == L"Microsoft SQL Server" ) // MS SQL SERVER
    {
        if( osid == WINDOWS )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND s.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', '' WHERE NOT EXISTS(SELECT * FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
        else if( osid == GTK )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND s.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' WHERE NOT EXISTS(SELECT * FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
        else if( osid == QT )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND s.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' WHERE NOT EXISTS(SELECT * FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
        else if( osid == OSX )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND s.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' WHERE NOT EXISTS(SELECT * FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        if( pimpl.m_versionMajor >= 8 )
        {
            if( osid == WINDOWS )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0,, 1, 0, 'MS Sans Serif', '' );";
            else if( osid == GTK )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' );";
            else if( osid == QT )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' );";
            else if( osid == OSX )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' );";
        }
        else
        {
            if( osid == WINDOWS )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', '' );";
            else if( osid == GTK )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' );";
            else if( osid == QT )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' );";
            else if( osid == OSX )
                qry2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), '', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' );";
        }
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        if( osid == WINDOWS )
            qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT c.oid FROM pg_class c, pg_namespace nc WHERE nc.oid = c.relnamespace AND nc.nspname = ? AND c.relname = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == GTK )
            qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT c.oid FROM pg_class c, pg_namespace nc WHERE nc.oid = c.relnamespace AND nc.nspname = ? AND c.relname = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == QT )
            qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT c.oid FROM pg_class c, pg_namespace nc WHERE nc.oid = c.relnamespace AND nc.nspname = ? AND c.relname = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == OSX )
            qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT c.oid FROM pg_class c, pg_namespace nc WHERE nc.oid = c.relnamespace AND nc.nspname = ? AND c.relname = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'),, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' ) ON CONFLICT DO NOTHING;";
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        if( osid == WINDOWS )
            qry2 = L"MERGE INTO abcattbl t USING( SELECT ? AS abt_os, ?.? AS abt_tnam, ? AS abt_ownr FROM DUAL ) s ON(t.abt_os = s.abt_os AND t.abt_tnam = s.abt_tnam AND t.abt_ownr = s.abt_ownr) WHEN NOT MATCHED THEN INSERT VALUES( ?, ?, (SELECT object_id FROM all_objects WHERE owner = ? AND object_name = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == GTK )
            qry2 = L"MERGE INTO abcattbl t USING( SELECT ? AS abt_os, ?.? AS abt_tnam, ? AS abt_ownr FROM DUAL ) s ON(t.abt_os = s.abt_os AND t.abt_tnam = s.abt_tnam AND t.abt_ownr = s.abt_ownr) WHEN NOT MATCHED THEN INSERT VALUES( ?, ?, (SELECT object_id FROM all_objects WHERE owner = ? AND object_name = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == QT )
            qry2 = L"MERGE INTO abcattbl t USING( SELECT ? AS abt_os, ?.? AS abt_tnam, ? AS abt_ownr FROM DUAL ) s ON(t.abt_os = s.abt_os AND t.abt_tnam = s.abt_tnam AND t.abt_ownr = s.abt_ownr) WHEN NOT MATCHED THEN INSERT VALUES( ?, ?, (SELECT object_id FROM all_objects WHERE owner = ? AND object_name = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'), 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' ) ON CONFLICT DO NOTHING;";
        else if( osid == OSX )
            qry2 = L"MERGE INTO abcattbl t USING( SELECT ? AS abr_os, ?.? AS abt_tnam, ? AS abt_ownr FROM DUAL ) s ON(t.abt_os = s.abt_os AND t.abt_tnam = s.abt_tnam AND t.abt_ownr = s.abt_ownr) WHEN NOT MATCHED THEN INSERT VALUES( ?, ?, (SELECT object_id FROM all_objects WHERE owner = ? AND object_name = ?), COALESCE((SELECT tableowner FROM pg_tables WHERE tablename = ? AND schemaname = ?), 'postgres'),, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' ) ON CONFLICT DO NOTHING;";
    }
    if( pimpl.m_subtype == L"Sybase SQL Anywhere" || pimpl.m_subtype == L"SQL Anywhere" )
    {
/**        if( pimpl.m_versionMajor >= 9 )
        {
            if( osid == WINDOWS )
                qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSER u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', '' ON EXISTING SKIP;";
            else if( osid == GTK )
                qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSER u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' ON EXIATING SKIP;";
            else if( osid == QT )
                qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSER u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' ON EXISTING SKIP;";
            else if( osid == OSX )
                qry2 = L"INSERT INTO abcattbl VALUES( ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSER u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' WHERE NOT EXISTS(SELECT * FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?) ON EXISTING SKIP;";
        }
        else*/
        {
            if( osid == WINDOWS )
                qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSERPERM u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', '' FROM dummy WHERE NOT EXISTS(SELECT 1 FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
            else if( osid == GTK )
                qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSERPERM u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '' WHERE NOT EXISTS(SELECT 1 FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
            else if( osid == QT )
                qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSERPERM u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '' WHERE NOT EXISTS(SELECT 1 FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
            else if( osid == OSX )
                qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT t.table_id FROM SYS.SYSTABLE t, SYS.SYSUSERPERM u WHERE t.creator = u.user_id AND u.user_name = ? AND t.table_name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', '' WHERE NOT EXISTS(SELECT 1 FROM abcattbl WHERE abt_tnam=? AND abt_ownr=? AND abt_os=?);";
        }
    }
    if( pimpl.m_subtype == L"Adaptive Server Enterprise" || pimpl.m_subtype == L"ASE" )
    {
        if( osid == WINDOWS )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.users u WHERE o.uid = u.uid AND u.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 1, 0, 'MS Sans Serif', '';";
        else if( osid == GTK )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.users u WHERE o.uid = u.uid AND u.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', 8, 400, 'N', 'N', 0, 34, 0, 'Serif', '';";
        else if( osid == QT )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.users u WHERE o.uid = u.uid AND u.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', 8, 400, 'N', 'N', 0, 34, 0, 'Cantrell', '';";
        else if( osid == OSX )
            qry2 = L"INSERT INTO abcattbl SELECT ?, ?, (SELECT object_id FROM sys.objects o, sys.users u WHERE o.uid = u.uid AND u.name = ? AND o.name = ?),  ?, 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif', 8, 400, 'N', 'N', 0, 34, 0, 'MS Sans Serif',;";
    }
    std::unique_ptr<SQLWCHAR[]> catalogDB( new SQLWCHAR[pimpl.m_dbName.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> schemaDB( new SQLWCHAR[5] );
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[qry2.length() + 2] );
    memset( qry.get(), '\0', qry2.length() + 2 );
    uc_to_str_cpy( qry.get(), qry2 );
    SQLWCHAR *catalogName = nullptr;
    SQLTablesDataBinding *catalog = (SQLTablesDataBinding *) malloc( 5 * sizeof( SQLTablesDataBinding ) );
    ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    else
    {
        std::unique_ptr<SQLWCHAR[]> tableDB( new SQLWCHAR[5] );
        memset( tableDB.get(), '\0', 5 );
        uc_to_str_cpy( tableDB.get(), L"%" );
        memset( catalogDB.get(), '\0', pimpl.m_dbName.length() + 2 );
        uc_to_str_cpy( catalogDB.get(), pimpl.m_dbName );
        memset( schemaDB.get(), '\0', 5 );
//        uc_to_str_cpy( catalogDB.get(), L"%" );
        uc_to_str_cpy( schemaDB.get(), L"%" );
        if( ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 9 ) || pimpl.m_subtype != L"Sybase SQL Anywhere" )
        {
            for( int i = 0; i < 5; i++ )
            {
                catalog[i].TargetType = SQL_C_WCHAR;
                catalog[i].BufferLength = ( bufferSize + 1 ) * sizeof( SQLWCHAR );
                catalog[i].TargetValuePtr = malloc( sizeof( unsigned char ) * catalog[i].BufferLength );
                ret = SQLBindCol( m_hstmt, (SQLUSMALLINT) i + 1, catalog[i].TargetType, catalog[i].TargetValuePtr, catalog[i].BufferLength, &( catalog[i].StrLen_or_Ind ) );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                    break;
                }
            }
        }
        if(  pimpl.m_subtype == L"Oracle"  )
        {
            memset( catalogDB.get(), '\0', 5 );
        }
        std::unique_ptr<SQLWCHAR[]> owner( new SQLWCHAR[130] ), table_name( new SQLWCHAR[130] );
        memset( owner.get(), '\0', 130 );
        memset( table_name.get(), '\0', 130 );
        SQLLEN ind[2];
        if( !result )
        {
            if( pimpl.m_subtype != L"MySQL" )
            {
                if( pimpl.m_subtype == L"Sybase SQL Anywhere"  && pimpl.m_versionMajor <= 9 )
                {
                    std::wstring temp = L"SELECT u.user_name, t.table_name FROM sys.systable t, sys.sysuserperm u WHERE t.creator = u.user_id ORDER BY u.user_name, t.table_name";
                    qry.reset( new SQLWCHAR[temp.length() + 2] );
                    memset( qry.get(), '\0', temp.length() + 2 );
                    uc_to_str_cpy( qry.get(), temp );
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                }
                else
                {
                    ret = SQLTables( m_hstmt, catalogDB.get(), SQL_NTS, schemaDB.get(), SQL_NTS, tableDB.get(), SQL_NTS, nullptr, 0 );
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
                if( !result && ( pimpl.m_subtype == L"Sybase SQL Anywhere"  && pimpl.m_versionMajor <= 9 ) )
                {
                    ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, owner.get(), 130, &ind[0] );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, table_name.get(), 130, &ind[1] );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                        }
                    }
                }
            }
            else
            {
                qry.reset( new SQLWCHAR[512] );
                memset( qry.get(), '\0', 512 );
                uc_to_str_cpy( qry.get(), L"SELECT table_schema, table_name FROM information_schema.tables WHERE table_schema = 'information_schema' OR table_schema = 'mysql' OR table_schema = 'performance_schema' OR table_schema = 'sys' OR table_schema = '" + pimpl.m_dbName + L"'" );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
            {
                SQLWCHAR *schemaName = nullptr, *tableName = nullptr;
                schema = L"";
                table = L"";
                if( pimpl.m_subtype != L"MySQL" )
                {
                    if( !result && ( pimpl.m_subtype == L"Sybase SQL Anywhere"  && pimpl.m_versionMajor <= 9 ) )
                    {
                        cat = pimpl.m_dbName;
                        schemaName = owner.get();
                        tableName = table_name.get();
                    }
                    else
                    {
                        if( catalog[0].StrLen_or_Ind != SQL_NULL_DATA )
                            catalogName = (SQLWCHAR *) catalog[0].TargetValuePtr;
                        if( catalog[1].StrLen_or_Ind != SQL_NULL_DATA )
                            schemaName = (SQLWCHAR *) catalog[1].TargetValuePtr;
                        if( catalog[2].StrLen_or_Ind != SQL_NULL_DATA )
                            tableName = (SQLWCHAR *) catalog[2].TargetValuePtr;
                        cat = L"";
                        str_to_uc_cpy( cat, catalogName );
                    }
                }
                else
                {
                    schemaName = new SQLWCHAR[70];
                    tableName = new SQLWCHAR[70];
                    cat = L"def";
                    ret = SQLGetData( m_hstmt, 1, SQL_C_WCHAR,schemaName, 70, nullptr );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                    if( !result )
                    {
                        ret = SQLGetData( m_hstmt, 2, SQL_C_WCHAR, tableName, 70, nullptr );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                        }
                    }
                }
                str_to_uc_cpy( schema, schemaName );
                str_to_uc_cpy( table, tableName );
                if( pimpl.m_subtype == L"SQL Anywhere" )
                    cat = pimpl.m_dbName;
                pimpl.m_tableDefinitions[cat].push_back( TableDefinition( cat, schema, table ) );
                count++;
                if( pimpl.m_subtype == L"MySQL" )
                {
                    delete[] schemaName;
                    schemaName = nullptr;
                    delete[] tableName;
                    tableName = nullptr;
                }
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            }
            else
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
        if( !result )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &statement );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            if( pimpl.m_subtype != L"Oracle" )
            {
                std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[30] );
                memset( qry1.get(), '\0', 30 );
                uc_to_str_cpy( qry1.get(), L"BEGIN" );
                if( pimpl.m_subtype == L"Microsoft SQL Server" ||
                    pimpl.m_subtype == L"Sybase SQL Anywhere" ||
                    pimpl.m_subtype == L"SQL Anywhere" ||
                    pimpl.m_subtype == L"Adaptive Server Enterprise" ||
                    pimpl.m_subtype == L"ASE" )
                    uc_to_str_cpy( qry1.get(), L" TRANSACTION" );
                ret = SQLExecDirect( statement, qry1.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, statement );
                    result = 1;
                }
            }
        }
        if( !result && pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[30] );
            memset( qry1.get(), '\0', 30 );
            uc_to_str_cpy( qry1.get(), L"SET NOCOUNT ON" );
            ret = SQLExecDirect( statement, qry1.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
        }
        if( !result && pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[50] );
            memset( qry1.get(), '\0', 50 );
            uc_to_str_cpy( qry1.get(), L"SET TRANSACTION ISOLATION LEVEL SERIALIZABLE" );
            ret = SQLExecDirect( statement, qry1.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLPrepare( statement, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindParameter( statement, 1, SQL_PARAM_INPUT, SQL_C_TINYINT, SQL_TINYINT, 0, 0, &osid, 0, &cbParam[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
        }
        if( !result )
        {
            for( std::map<std::wstring, std::vector<TableDefinition> >::iterator it = pimpl.m_tableDefinitions.begin(); it != pimpl.m_tableDefinitions.end(); ++it )
            {
                for( std::vector<TableDefinition>::iterator it1 = (*it).second.begin(); it1 < (*it).second.end(); ++it1 )
                {
                    auto len = (*it1).schemaName.length() + 2 + (*it1).tableName.length() + 2;
                    auto tableNameLen = (*it1).tableName.length() + 2;
                    auto schemaNameLen = (*it1).schemaName.length() + 2;
                    std::unique_ptr<SQLWCHAR[]> tableName( new SQLWCHAR[tableNameLen] );
                    std::unique_ptr<SQLWCHAR[]> schemaName( new SQLWCHAR[schemaNameLen] );
                    std::unique_ptr<SQLWCHAR[]> fullName( new SQLWCHAR[len] );
                    memset( fullName.get(), '\0', len );
                    memset( tableName.get(), '\0', tableNameLen );
                    memset( schemaName.get(), '\0', schemaNameLen );
                    uc_to_str_cpy( tableName.get(), (*it1).tableName );
                    uc_to_str_cpy( schemaName.get(), (*it1).schemaName );
                    if( (*it1).schemaName.empty() && !cat.empty() )
                    {
                        schema = cat;
                        copy_uc_to_uc( fullName.get(), catalogName );
                        uc_to_str_cpy( fullName.get(), L"." );
                        uc_to_str_cpy( fullName.get(), (*it1).tableName );
                    }
                    else
                    {
                        uc_to_str_cpy( fullName.get(), (*it1).schemaName );
                        uc_to_str_cpy( fullName.get(), L"." );
                        uc_to_str_cpy( fullName.get(), (*it1).tableName );
                    }
                    if( !result )
                    {
                        ret = SQLBindParameter( statement, 2, SQL_PARAM_INPUT, m_valueType, m_paramType, 128, 0, fullName.get(), ( len + 1 ) * sizeof( SQLWCHAR ), &cbParam[1] );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR, statement );
                            result = 1;
                            break;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindParameter( statement, 3, SQL_PARAM_INPUT, m_valueType, m_paramType, schemaNameLen, 0, schemaName.get(), 0, &cbParam[2] );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR, statement );
                            result = 1;
                            break;
                        }
                    }
                    if( !result )
                    {
                        if( pimpl.m_subtype != L"Oracle" )
                        {
                            ret = SQLBindParameter( statement, 4, SQL_PARAM_INPUT, m_valueType, m_paramType, tableNameLen, 0, tableName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                    }
                    if( pimpl.m_subtype == L"Microsoft SQL Server" ) // MS SQL SERVER
                    {
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 5, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaNameLen, 0, schemaName.get(), 0, &cbParam[4] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 6, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, len, 0, fullName.get(), 0, &cbParam[4] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 7, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaNameLen, 0, schemaName.get(), 0, &cbParam[5] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 8, SQL_PARAM_INPUT, SQL_C_TINYINT, SQL_TINYINT, 0, 0, &osid, 0, &cbParam[2] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                            }
                        }
                    }
                    if( pimpl.m_subtype == L"MySQL" )
                    {
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 5, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableNameLen, 0, tableName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 6, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaNameLen, 0, schemaName.get(), 0, &cbParam[2] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                    }
                    if( pimpl.m_subtype == L"PostgreSQL" )
                    {
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 3, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableNameLen, 0, tableName.get(), 0, &cbParam[2] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 4, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaNameLen, 0, schemaName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 5, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableNameLen, 0, tableName.get(), 0, &cbParam[2] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 6, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaNameLen, 0, schemaName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                    }
                    if( pimpl.m_subtype == L"SQL Anywhere" || L"Sybase SQL Anywhere" )
                    {
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 5, SQL_PARAM_INPUT, m_valueType, m_paramType, schemaNameLen, 0, schemaName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 6, SQL_PARAM_INPUT, m_valueType, m_paramType, 128, 0, fullName.get(), ( len + 1 ) * sizeof( SQLWCHAR ), &cbParam[1] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 7, SQL_PARAM_INPUT, m_valueType, m_paramType, schemaNameLen, 0, schemaName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 8, SQL_PARAM_INPUT, SQL_C_TINYINT, SQL_TINYINT, 0, 0, &osid, 0, &cbParam[2] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                            }
                        }
                    }
                    if( pimpl.m_subtype == L"Adaptive Server Enterprise" )
                    {
                        if( !result )
                        {
                            ret = SQLBindParameter( statement, 7, SQL_PARAM_INPUT, m_valueType, m_paramType, schemaNameLen, 0, schemaName.get(), 0, &cbParam[3] );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                                result = 1;
                                break;
                            }
                        }
                    }
                    if( !result )
                    {
                        ret = SQLExecute( statement );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR, statement );
                            result = 1;
                            break;
                        }
                    }
                    if( !result && ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor <= 9 ) )
                    {
                        ret = SQLCloseCursor( statement );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR, statement );
                            result = 1;
                            break;
                        }
                    }
                }
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
            if( !result && pimpl.m_subtype == L"Microsoft SQL Server" )
            {
                std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[30] );
                memset( qry1.get(), '\0', 30 );
                uc_to_str_cpy( qry1.get(), L"SET NOCOUNT OFF" );
                ret = SQLExecDirect( statement, qry1.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, statement );
                    result = 1;
                }
            }
            if( !result && pimpl.m_subtype == L"Microsoft SQL Server" )
            {
                std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[50] );
                memset( qry1.get(), '\0', 50 );
                uc_to_str_cpy( qry1.get(), L"SET TRANSACTION ISOLATION LEVEL READ COMMITTED" );
                ret = SQLExecDirect( statement, qry1.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, statement );
                    result = 1;
                }
            }
            if( !result )
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            else
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            ret = SQLFreeHandle( SQL_HANDLE_STMT, statement );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, statement );
                result = 1;
            }
            statement = 0;
        }
    }
    for( int i = 0; i < 5; i++ )
    {
        if( pimpl.m_subtype != L"Sybase SQL Anywhere" )
        {
            free( catalog[i].TargetValuePtr );
            catalog[i].TargetValuePtr = nullptr;
        }
    }
    free( catalog );
    catalog = nullptr;
    if( !result )
        m_numOfTables = count;
    return result;
}

int ODBCDatabase::CreateIndex(const std::wstring &command, const std::wstring &index_name, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    SQLRETURN ret;
    int result = 0;
    SQLWCHAR *query = nullptr;
    ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS || ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, 1, m_hstmt );
        result = 1;
    }
    if( !result )
    {
        auto qry = new SQLWCHAR[30];
        memset( qry, '\0', 30 );
        uc_to_str_cpy( qry, L"BEGIN TRANSACTION" );
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        delete[] qry;
        qry = nullptr;
        if( ret != SQL_SUCCESS || ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 1, m_hstmt );
            result = 1;
        }
    }
    if( !result )
    {
        query = new SQLWCHAR[command.length() + 2];
        memset( query, '\0', command.length() + 2 );
        uc_to_str_cpy( query, command );
        bool exists = IsIndexExists( index_name, catalogName, schemaName, tableName, errorMsg );
        if( exists )
        {
            std::wstring temp1 = L"Index ";
            temp1 += index_name;
            temp1 += L" already exists.";
            errorMsg.push_back( temp1 );
            result = 1;
        }
        else if( !errorMsg.empty() )
            result = 1;
        else
        {
            ret = SQLExecDirect( m_hstmt, query, SQL_NTS );
            delete[] query;
            query = nullptr;
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 1, m_hstmt );
                result = 1;
            }
            if( result == 1 )
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            else
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 1, m_hstmt );
                result = 1;
            }
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 1, m_hstmt );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    else
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    return result;
}

int ODBCDatabase::DropIndex(const std::wstring &fullTableName, const std::wstring &indexName, const DropIndexOption &options, std::vector<std::wstring> &errorMsg)
{
    SQLWCHAR *qry = nullptr;
    std::wstring query = L"";
    int result = 0;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        std::wstring withOptions = L"WITH ";
        if( options.m_maxdop > 0 )
            withOptions += L"MAXDOP = " + std::to_wstring( options.m_maxdop );
        if( options.m_online )
            withOptions += L" ONLINE = ON";
        if( options.m_moveto != L"default" )
            withOptions += L" MOVE TO " + options.m_moveto;
        if( options.m_filestream != L"default" )
            withOptions += L" FILESTREAM_ON " + options.m_filestream;
        query = L"DROP INDEX " + indexName + L" ON " + fullTableName;
        if( withOptions.length() > 5 )
            query += L" " + withOptions;
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        query = L"DROP INDEX ";
        if( options.m_concurrent )
            query += L"CONCURRENTLY ";
        query += indexName;
        if( options.m_cascade )
            query += L" CASCADE";
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        query = L"DROP INDEX " + indexName + L" ON " + fullTableName;
        switch( options.m_algorythm )
        {
        case 1:
            query += L" ALGORITHM = INPLACE";
            break;
        case 2:
            query += L" ALGORITHM = COPY";
            break;
        }
        switch( options.m_locks )
        {
        case 1:
            query += L" LOCK = NONE";
            break;
        case 2:
            query += L" LOCK = SHARED";
            break;
        case 3:
            query += L" LOCK = EXCLUSIVE";
            break;
        }
    }
    if( pimpl.m_subtype == L"Oeacle" )
    {
        query = L"DROP INDEX " + indexName;
        if( options.m_online )
            query += L" ONLINE";
        if( options.m_force )
            query += L" FORCE";
        if( options.m_immediate )
            query += L" IMMEDIATE INVALIDATION";
        else
            query += L" DEFERRED INVALIDATION";
    }
    qry = new SQLWCHAR[query.length() + 2];
    memset( qry, '\0', query.length() + 2 );
    uc_to_str_cpy( qry, query );
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        result = 1;
        GetErrorMessage( errorMsg, STMT_ERROR );
    }
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    delete[] qry;
    qry = nullptr;
    if( !result )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 1, m_hstmt );
            result = 1;
        }
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 1, m_hstmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

bool ODBCDatabase::IsIndexExists(const std::wstring &indexName, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    SQLRETURN ret;
    SQLWCHAR *query = nullptr;
    bool exists = false;
    std::wstring query1;
    SQLWCHAR *index_name = nullptr, *table_name = nullptr, *schema_name = nullptr;
    SQLLEN cbIndexName = SQL_NTS, cbTableName = SQL_NTS, cbSchemaName = SQL_NTS;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query1 = L"SELECT 1 FROM " + catalogName + L".sys.indexes WHERE name = ? AND object_id = OBJECT_ID( ? ) );";
    if( pimpl.m_subtype == L"MySQL" )
        query1 = L"SELECT 1 FROM information_schema.statistics WHERE index_name = ? AND table_name = ? AND schema_name = ? AND table_catalog = ?;";
    if( pimpl.m_subtype == L"PostgreSQL" )
        query1 = L"SELECT 1 FROM " + catalogName + L".pg_catalog.pg_indexes WHERE indexname = $1 AND tablename = $2 AND schemaname = $3;";
	if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query1 = L"SELECT 1 FROM sysindexes ind, sysobjects obj WHERE obj.id = ind.id AND ind.name = ? AND obj.name = ?";
    if( pimpl.m_subtype == L"Oracle" )
        query1 = L"SELECT 1 FROM user_indexes WHERE index_name = ?;";
    index_name = new SQLWCHAR[indexName.length() + 2];
    memset( index_name, '\0', indexName.length() + 2 );
    uc_to_str_cpy( index_name, indexName );
    if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"PostgreSQL" )
    {
        table_name = new SQLWCHAR[tableName.length() + 2];
        schema_name = new SQLWCHAR[schemaName.length() + 2];
        memset( table_name, '\0', tableName.length() + 2 );
        memset( schema_name, '\0', schemaName.length() + 2 );
        uc_to_str_cpy( schema_name, schemaName );
        uc_to_str_cpy( table_name, tableName );
    }
    else
    {
        table_name = new SQLWCHAR[tableName.length() + schemaName.length() + 2];
        memset( table_name, '\0', tableName.length() + schemaName.length() + 2 );
        uc_to_str_cpy( table_name, schemaName );
        uc_to_str_cpy( table_name, L"." );
        uc_to_str_cpy( table_name, tableName );
    }
    ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
    {
        query = new SQLWCHAR[query1.length() + 2];
        memset( query, '\0', query1.size() + 2 );
        uc_to_str_cpy( query, query1 );
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, indexName.length(), 0, index_name, 0, &cbIndexName );
        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
        {
            ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableName.length(), 0, table_name, 0, &cbTableName );
            if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
            {
                if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"PostgreSQL" )
                    ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaName.length(), 0, schema_name, 0, &cbSchemaName );
                if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                {
                    ret = SQLPrepare( m_hstmt, query, SQL_NTS );
                    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                    {
                        ret = SQLExecute( m_hstmt );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            ret = SQLFetch( m_hstmt );
                            if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                            {
                                exists = true;
                            }
                            else if( ret != SQL_NO_DATA )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR );
                            }
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                        }
                    }
                    else
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                    }
                }
                else
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                }
            }
            else
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
            }
        }
        else
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        else
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 1, m_hstmt );
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
        else
            m_hstmt = 0;
    }
    else
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
    }
    delete[] index_name;
    index_name = nullptr;
    delete[] table_name;
    table_name = nullptr;
    delete[] schema_name;
    schema_name = nullptr;
    delete[] query;
    query = nullptr;
    return exists;
}

int ODBCDatabase::GetTableProperties(DatabaseTable *table, std::vector<std::wstring> &errorMsg)
{
    int result = 0, id;
    unsigned short dataFontSize = 0, dataFontWeight = 0,  dataFontStriken = 0, headingFontSize = 0, headingFontWeight = 0, headingFontStriken = 0, labelFontSize = 0, labelFontWeight = 0, labelFontStriken = 0;
    unsigned short dataFontCharacterSet = 0, headingFontCharacterSet = 0, labelFontCharacterSet = 0, dataFontPixelSize = 0, headingFontPixelSize = 0, labelFontPixelSize = 0;
    SQLWCHAR dataFontUnderline[2], headingFontUnderline[2], dataFontItalic[2], headingFontItalic[2], labelFontItalic[2], dataFontName[20], headingFontName[20], labelFontName[20];
    SQLWCHAR comments[226], labelFontUnderline[2];
    SQLLEN cbDataFontSize = 0, cbDataFontWeight = 0, cbDataFontItalic = SQL_NTS, cbDataFontUnderline = SQL_NTS, cbDataFontStriken = SQL_NTS, cbDataFontName = SQL_NTS, cbHeadingFontSize = 0, cbHeadingFontWeight = 0;
    SQLLEN cbHeadingFontItalic = SQL_NTS,  cbHeadingFontUnderline = SQL_NTS, cbHeadingFontStriken = 0, cbHeadingFontName = SQL_NTS, cbComment = SQL_NTS;
    SQLLEN cbLabelFontSize = 0, cbLabelFontWeight = 0, cbLabelFontItalic = SQL_NTS, cbLabelFontUnderline = SQL_NTS, cbLabelFontStriken = 0, cbLabelFontName = SQL_NTS;
    SQLLEN cbDataFontCharacterSet = 0, cbHeadingFontCharacterSet = 0, cbLabelFontCharacterSet = 0, cbDataFontPixelSize = 0, cbHeadingFontPixelSize = 0, cbLabelFontPixelSize = 0;
    std::wstring query = L"SELECT abd_fhgt, abd_fwgt, abd_fitl, abd_funl, abd_fstr, abd_fchr, abd_fptc, rtrim(abd_ffce), abh_fhgt, abh_fwgt, abh_fitl, abh_funl, abh_fstr, abh_fchr, abh_fptc, rtrim(abh_ffce), abl_fhgt, abl_fwgt, abl_fitl, abl_funl, abl_fstr, abl_fchr, abl_fptc, rtrim(abl_ffce), rtrim(abt_cmnt) FROM abcattbl WHERE rtrim(abt_tnam) = ";
    std::wstring query1, query2;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        query1 = L"SELECT i.name, i.type_desc, i.is_padded, i.fill_factor, i.ignore_dup_key, st.no_recompute";
        if( pimpl.m_versionMajor >= 12 )
            query1 += L", st.is_incremental";
        query1 += L", i.allow_row_locks, i.allow_page_locks";
        if( pimpl.m_versionMajor >= 15 )
            query1 += L", i.optimize_for_sequential_key";
        if( pimpl.m_versionMajor >= 13 )
            query1 += L", i.compression_delay";
        query1 += L", p.data_compression_desc, p.partition_number";
        if( pimpl.m_versionMajor >= 16 )
            query1 += L", p.xml_compression";
        query1 += L" FROM sys.indexes i, sys.tables t, sys.schemas s, sys.stats st, sys.partitions p WHERE i.object_id = t.object_id AND i.is_primary_key = 1 AND s.name = ? AND t.name = ? AND t.schema_id = s.schema_id AND i.object_id = st.object_id AND i.index_id = st.stats_id AND i.object_id = p.object_id AND i.index_id = p.index_id;";
        query2 = L"SELECT f.name FROM sys.filegroups f";
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        query1 = L"SELECT c.relname AS name, ixs.tablespace AS tbspace, am.amname AS type";
        if( pimpl.m_versionMajor >= 11 )
            query1 += L", ARRAY(SELECT a.attname FROM pg_attribute a WHERE a.attrelid = idx.indrelid AND a.attnum = ANY(idx.indkey) AND a.attnum > 0 ORDER BY array_position(idx.indkey, a.attnum) OFFSET idx.indnkeyatts) AS included";
        query1 += L", c.reloptions AS storage FROM pg_am am, pg_index idx, pg_class c, pg_namespace n, pg_class t, pg_indexes ixs WHERE am.oid = c.relam AND ixs.indexname = c.relname AND c.oid = idx.indexrelid AND t.oid = idx.indrelid AND n.oid = c.relnamespace AND idx.indisprimary AND n.nspname = ? AND t.relname = ?;";
        if( pimpl.m_versionMajor >= 18 )
            query2 = L"SELECT conperiod FROM pg_constraint c WHERE conname = ?";
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        query1 = L"SELECT constraint_name, index_type, index_comment, is_visible, create_options";
        if( pimpl.m_versionMajor >= 8 && pimpl.m_versionMinor >= 0 && pimpl.m_versionRevision >= 21 )
            query1 += L", engine_attribute, secondary_engine_attribute";
        query1 += L" FROM information_schema.statistics s, information_schema.tables t, information_schema.table_constraints tc WHERE s.table_schema = ? AND s.table_name = ? AND index_name = 'primary' AND s.table_schema = t.table_schema AND s.table_name = t.table_name AND tc.table_name = s.table_name AND tc.table_schema = s.table_schema;";
        // get key_block_size for MyISAM (check CREATE_OPTIONS for KEY_BLOCK_SIZE=n)
        // SHOW CREATE TABLE 'table_name';
    }
    if( pimpl.m_subtype == L"SQL Anywhere" )
    {
        query1 = L"SELECT si.index_name as IdxName, ISNULL( st.clustered_index_id, 0 ) as ClusteredIdxID FROM sys.systab st, sys.sysidx si, sys.sysuser u WHERE st.table_id = si.table_id AND si.index_category = 1 AND u.user_name = ? AND st.table_name = ? AND st.creator = u.user_id";
    }
    std::wstring tableName = table->GetTableName(), schemaName = table->GetSchemaName(), ownerName = table->GetTableOwner();
    if( m_osId & ( 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 ) ) // Windows
        id = WINDOWS;
    else if( m_osId & ( 1 << 0 | 1 << 1 ) ) // Mac
        id = OSX;
    else // *nix
    {
#ifdef __DBGTK__
        id = GTK;
#else
        id = QT;
#endif
    }
    std::wstring t = L"";
    if( pimpl.m_subtype != L"MySQL" )
    {
        t = schemaName + L".";
        t += tableName;
    }
    else
    {
        t = schemaName + L"/";
        t += tableName;
    }
    query += L"'";
    query += t;
    query += L"'";
    query += L" AND rtrim(abt_ownr) = ";
    query += L"'";
    query += ownerName;
    query += L"' AND abt_os = ";
    query += std::to_wstring( id );
    query += L";";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.size() + 2 );
    uc_to_str_cpy( qry.get(), query );
    TableProperties prop;
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR  );
        result = 1;
    }
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &dataFontSize, 0, &cbDataFontSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 2, SQL_C_SSHORT, &dataFontWeight, 0, &cbDataFontWeight );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, &dataFontItalic, 4, &cbDataFontItalic );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, &dataFontUnderline, 4, &cbDataFontUnderline );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 5, SQL_C_SSHORT, &dataFontStriken, 2, &cbDataFontStriken );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 6, SQL_C_SSHORT, &dataFontCharacterSet, 0, &cbDataFontCharacterSet );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 7, SQL_C_SSHORT, &dataFontPixelSize, 0, &cbDataFontPixelSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 8, SQL_C_WCHAR, &dataFontName, 44, &cbDataFontName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 9, SQL_C_SSHORT, &headingFontSize, 0, &cbHeadingFontSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 10, SQL_C_SSHORT, &headingFontWeight, 0, &cbHeadingFontWeight );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 11, SQL_C_WCHAR, &headingFontItalic, 4, &cbHeadingFontItalic );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 12, SQL_C_WCHAR, &headingFontUnderline, 4, &cbHeadingFontUnderline );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 13, SQL_C_SSHORT, &headingFontStriken, 2, &cbHeadingFontStriken );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 14, SQL_C_SSHORT, &headingFontCharacterSet, 0, &cbHeadingFontCharacterSet );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 15, SQL_C_SSHORT, &headingFontPixelSize, 0, &cbHeadingFontPixelSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 16, SQL_C_WCHAR, &headingFontName, 44, &cbHeadingFontName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 17, SQL_C_SSHORT, &labelFontSize, 0, &cbLabelFontSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 18, SQL_C_SSHORT, &labelFontWeight, 0, &cbLabelFontWeight );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 19, SQL_C_WCHAR, &labelFontItalic, 4, &cbLabelFontItalic );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 20, SQL_C_WCHAR, &labelFontUnderline, 4, &cbLabelFontUnderline );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
               }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 21, SQL_C_SSHORT, &labelFontStriken, 3, &cbLabelFontStriken );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 22, SQL_C_SSHORT, &labelFontCharacterSet, 0, &cbLabelFontCharacterSet );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 23, SQL_C_SSHORT, &labelFontPixelSize, 0, &cbLabelFontPixelSize );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 24, SQL_C_WCHAR, &labelFontName, 44, &cbLabelFontName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 25, SQL_C_WCHAR, &comments, 226, &cbComment );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFetch( m_hstmt );
        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
        {
            std::wstring name;
            prop.m_dataFontSize = dataFontSize;
            prop.m_dataFontWeight = dataFontWeight;
            prop.m_dataFontItalic = dataFontItalic[0] == 'Y';
            prop.m_dataFontUnderline = dataFontUnderline[0] == 'Y';
            prop.m_dataFontStrikethrough = dataFontStriken == 1;
            prop.m_dataFontCharacterSet = dataFontCharacterSet;
            prop.m_dataFontPixelSize = dataFontPixelSize;
            str_to_uc_cpy( name, dataFontName );
            prop.m_dataFontName = name;
            name = L"";
            prop.m_headingFontSize = headingFontSize;
            prop.m_headingFontWeight = headingFontWeight;
            prop.m_headingFontItalic = headingFontItalic[0] == 'Y';
            prop.m_headingFontUnderline = headingFontUnderline[0] == 'Y';
            prop.m_headingFontStrikethrough = headingFontStriken == 1 ? true : false;
            prop.m_headingFontCharacterSet = headingFontCharacterSet;
            prop.m_headingFontPixelSize = headingFontPixelSize;
            str_to_uc_cpy( name, headingFontName );
            prop.m_headingFontName = name;
            name = L"";
            prop.m_labelFontSize = labelFontSize;
            prop.m_labelFontWeight = labelFontWeight;
            prop.m_labelFontItalic = labelFontItalic[0] == 'Y';
            prop.m_labelFontUnderline = labelFontUnderline[0] == 'Y';
            prop.m_labelFontStrikethrough = labelFontStriken == 1;
            prop.m_labelFontCharacterSer = labelFontCharacterSet;
            prop.m_labelFontPixelSize = labelFontPixelSize;
            str_to_uc_cpy( name, labelFontName );
            prop.m_labelFontName = name;
            name = L"";
            str_to_uc_cpy( name, comments );
            prop.m_comment = name;
            name = L"";
        }
        else if( ret == SQL_NO_DATA )
        {
            prop.Init( id );
            table->SetTableProperties( prop );
        }
        else
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( result == 1 )
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        else
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 1, m_hstmt );
            result = 1;
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    if( !result )
    {
        ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR  );
            result = 1;
        }
    }
    qry.reset( new SQLWCHAR[query1.length() + 2] );
    memset( qry.get(), '\0', query1.size() + 2 );
    uc_to_str_cpy( qry.get(), query1 );
    std::unique_ptr<SQLWCHAR[]> param1( new SQLWCHAR[schemaName.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> param2( new SQLWCHAR[tableName.length() + 2] );
    memset( param1.get(), '\0', schemaName.length() + 2 );
    memset( param2.get(), '\0', tableName.length() + 2 );
    uc_to_str_cpy( param1.get(), schemaName );
    uc_to_str_cpy( param2.get(), tableName );
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR  );
            result = 1;
        }
    }
    SQLLEN ind[4] = { SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS };
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schemaName.length(), 0, param1.get(), schemaName.length(), &ind[0] );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR  );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableName.length(), 0, param2.get(), tableName.length(), &ind[1] );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR  );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR  );
            result = 1;
        }
    }
    std::wstring pkName;
    SQLLEN ind1[13] = { SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS, SQL_NTS };
    std::unique_ptr<SQLWCHAR[]> blockSize( new SQLWCHAR[512] );
    std::unique_ptr<SQLWCHAR[]> attr1( new SQLWCHAR[1024] ), attr2( new SQLWCHAR[1024] );
    std::unique_ptr<SQLWCHAR[]> clustered( new SQLWCHAR[60] ), name( new SQLWCHAR[256] ), index_param( new SQLWCHAR[255] ), tablespace( new SQLWCHAR[64] ), included( new SQLWCHAR[256] ), desc( new SQLWCHAR[60] ), type( new SQLWCHAR[20] ), index_comment( new SQLWCHAR[1024] );
    memset( clustered.get(), '\0', 60 );
    SQLWCHAR visible[5];
    uc_to_str_cpy( clustered.get(), L"CLUSTERED" );
    memset( type.get(), '\0', 20 );
    memset( name.get(), '\0', 256 );
    memset( included.get(), '\0', 256 );
    memset( index_param.get(), '\0', 255 );
    memset( tablespace.get(), '\0', 64 );
    memset( desc.get(), '\0', 60 );
    memset( attr1.get(), '\0', 1024 );
    memset( attr2.get(), '\0', 1024 );
    uc_to_str_cpy( desc.get(), L"NONE" );
    unsigned char padIndex = 'N';
    short int fill = 0, ignoreDup = 0, noRecomp = 0, incremental = 0, rowLocks = 1, pageLocks = 1, sequential = 0, xml = 0;
    int delay = 0, partition = 1;
    SQLUINTEGER clusteredId = 0;
    if( !result && pimpl.m_subtype != L"MySQL" )
    {
        ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, name.get(), 130, &ind1[0] );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR  );
            result = 1;
        }
    }
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        SQLUSMALLINT i = 1;
        int lenInd = 0;
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_WCHAR, clustered.get(), 30, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_BIT, &padIndex, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &fill, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &ignoreDup, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &noRecomp, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result && pimpl.m_versionMajor >= 12 )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &incremental, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &rowLocks, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &pageLocks, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result && pimpl.m_versionMajor >= 15 )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &sequential, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result && pimpl.m_versionMajor >= 13 )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_SLONG, &delay, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_WCHAR, desc.get(), 30, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &partition, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result && pimpl.m_versionMajor >= 16  )
        {
            ret = SQLBindCol( m_hstmt, ++i, SQL_C_USHORT, &xml, 0, &ind1[++lenInd] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, tablespace.get(), 64, &ind1[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, type.get(), 20, &ind1[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, name.get(), 63, &ind1[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, type.get(), 20, &ind1[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, index_comment.get(), 1024, &ind1[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, visible, 5, &ind1[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 5, SQL_C_WCHAR, blockSize.get(), 512, &ind1[4] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
    }
    if( pimpl.m_subtype == L"SQL Anywhere" )
    {
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_ULONG, &clusteredId, sizeof( clusteredId ), &ind1[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
    }
    if( !result )
    {
        ret = SQLFetch( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR  );
            result = 1;
        }
    }
    if( !result )
    {
        str_to_uc_cpy( pkName, name.get() );
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            std::wstring option, description;
            str_to_uc_cpy( option, clustered.get() );
            str_to_uc_cpy( description, desc.get() );
            prop.pkOptions = std::make_shared<SQLServerPKOptions>( pkName, option == L"CLUSTERED", padIndex != 'N', fill, ignoreDup, noRecomp, incremental, rowLocks, pageLocks, sequential, delay, description, partition, xml );
        }
        if( pimpl.m_subtype == L"PostgreSQL" )
        {
            std::wstring options = L"", tbSpace, includedCol, indType;
            SQLWCHAR columnName[64];
            SQLSMALLINT nameLengthPtr, dataTypePtr, decimalDigitsPtr, nullablePtr;
            SQLULEN columnSIzePtr;
            str_to_uc_cpy( tbSpace, tablespace.get() );
            str_to_uc_cpy( indType, type.get() );
            if( tbSpace.empty() )
                tbSpace = L"default";
            if( pimpl.m_versionMajor >= 11 )
            {
                while( ( ret = SQLGetData( m_hstmt, 4, SQL_C_WCHAR, included.get(), 255, &ind[2] ) ) != SQL_NO_DATA )
                {
                    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                    {
                        auto numBytes = ind[2];
                        if( ind[2] == SQL_NO_TOTAL )
                            numBytes = 255;
                        else if( ind[2] > 255 )
                            numBytes = 255;
                        str_to_uc_cpy( includedCol, included.get() );
                    }
                    else
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
                includedCol.erase( 0, 1 );
                includedCol.pop_back();
            }
            SQLUSMALLINT pos = 0;
            if( pimpl.m_versionMajor >= 11 )
                pos = 5;
            else
                pos = 4;
            while( ( ret = SQLGetData( m_hstmt, pos, SQL_C_WCHAR, index_param.get(), 255, &ind[3] ) ) != SQL_NO_DATA )
            {
                if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                {
                    auto numBytes = ind[3];
                    if( numBytes == SQL_NULL_DATA )
                        break;
                    if( ind[3] == SQL_NO_TOTAL )
                        numBytes = 255;
                    else if( ind[3] > 255 )
                        numBytes = 255;
                    str_to_uc_cpy( options, index_param.get() );
                }
                else
                {
                    GetErrorMessage( errorMsg, STMT_ERROR  );
                    result = 1;
                }
                options.erase( 0, 1 );
                options.pop_back();
            }
            if( !result )
            {
                ret = SQLCloseCursor( m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR  );
                    result = 1;
                }
            }
            bool overlap = false;
            if( pimpl.m_versionMajor >= 18 )
            {
                qry.reset( new SQLWCHAR[query2.length() + 2] );
                memset( qry.get(), '\0', query2.length() + 2 );
                uc_to_str_cpy( qry.get(), query2 );
                if( !result  )
                {
                    ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindParameter( m_hstmt, 1, SQL_C_WCHAR, SQL_C_WCHAR, SQL_WCHAR, 63, 0, name.get(), 63, &ind[0] );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLExecute( m_hstmt );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
                if( !result )
                {
                    SQLBindCol( m_hstmt, 1, SQL_C_BIT, &overlap, 63, &ind[0] );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLFetch( m_hstmt );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                }
            }
            if( !result  )
                prop.pkOptions = std::make_shared<PostgresPKOptions>( pkName, indType, includedCol, options, tbSpace, overlap, false );
        }
        if( pimpl.m_subtype == L"MySQL" )
        {
            std::wstring pkType, comment, parser = L"", blockSizeParam, vis, attrib1 = L"", attrib2 = L"", conname = L"";
            str_to_uc_cpy( conname, name.get() );
            str_to_uc_cpy( pkType, type.get() );
            str_to_uc_cpy( comment, index_comment.get() );
            str_to_uc_cpy( blockSizeParam, blockSize.get() );
            str_to_uc_cpy( vis, visible );
            std::wregex pattern( L"key_block_size\\s+=\\s+\\d+", std::regex_constants::icase );
            std::wsmatch findings;
            int size = 0;
            if( std::regex_search( blockSizeParam, findings, pattern ) )
            {
                auto start = findings[0].first - blockSizeParam.begin();
            }
            if( pimpl.m_versionMajor >= 8 && pimpl.m_versionMinor >= 0 && pimpl.m_versionRevision >= 24 )
            {
                while( ( ret = SQLGetData( m_hstmt, 6, SQL_C_WCHAR, attr1.get(), 1024, &ind1[4] ) ) != SQL_NO_DATA )
                {
                    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                    {
                        auto numBytes = ind[2];
                        if( ind[2] == SQL_NO_TOTAL )
                            numBytes = 255;
                        else if( ind[2] > 255 )
                            numBytes = 255;
                        str_to_uc_cpy( attrib1, attr1.get() );
                    }
                    else
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
                while( ( ret = SQLGetData( m_hstmt, 7, SQL_C_WCHAR, attr2.get(), 1024, &ind1[5] ) ) != SQL_NO_DATA )
                {
                    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                    {
                        auto numBytes = ind[2];
                        if( ind[2] == SQL_NO_TOTAL )
                            numBytes = 255;
                        else if( ind[2] > 255 )
                            numBytes = 255;
                        str_to_uc_cpy( attrib2, attr2.get() );
                    }
                    else
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR  );
                        result = 1;
                    }
                }
            }
            if( !result )
                prop.pkOptions = std::make_shared<MySQLPKOptions>( conname.empty() ? L"PRIMARY" : conname, pkType, parser, comment, size, vis == L"Y", attrib1, attrib2  );
        }
        if( pimpl.m_subtype == L"SQL Anywhere" )
        {
            prop.pkOptions = std::make_shared<SQLAnywherePKOptions>( pkName, ( ind[1] == SQL_NULL_DATA || clusteredId == 0 ) ? false : true );
        }
        table->SetTableProperties( prop );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
    {
        GetErrorMessage( errorMsg, 1, m_hstmt );
        result = 1;
    }
    ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    m_hstmt = 0;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        if( !result )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        qry.reset( new SQLWCHAR[query2.length() + 2] );
        memset( qry.get(), '\0', query2.length() + 2 );
        memset( name.get(), '\0', 128 );
        uc_to_str_cpy( qry.get(), query2 );
        if( !result )
        {
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, name.get(), 128, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring temp;
                str_to_uc_cpy( temp, name.get() );
                std::dynamic_pointer_cast<SQLServerPKOptions>( prop.pkOptions )->m_filegroups.push_back( temp );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    UCHAR overlap = false;
    if( pimpl.m_subtype == L"PostgreSQL" && pimpl.m_versionMajor >= 18 && !pkName.empty() )
    {
        if( !result )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        qry.reset( new SQLWCHAR[query2.length() + 2] );
        memset( qry.get(), '\0', query2.length() + 2 );
        memset( name.get(), '\0', 128 );
        uc_to_str_cpy( qry.get(), query2 );
        if( !result )
        {
            ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, 64, 0, name.get(), 0, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLExecute( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR  );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_BIT, &overlap, sizeof( overlap ), &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
                std::dynamic_pointer_cast<PostgresPKOptions>( prop.pkOptions )->m_withoutOverlaps = overlap;
        }
        if( !result )
        {
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    if( result == 1 )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    }
    table->SetFullName( table->GetCatalog() + L"." + table->GetSchemaName() + L"." + table->GetTableName() );
    return 0;
}

int ODBCDatabase::SetTableProperties(const DatabaseTable *table, const TableProperties &properties, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int result = 0, id;
    bool exist;
    if( m_osId & ( 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 ) ) // Windows
        id = WINDOWS;
    else if( m_osId & ( 1 << 0 | 1 << 1 ) ) // Mac
        id = OSX;
    else // *nix
    {
#ifdef __DBGTK__
        id = GTK;
#else
        id = QT;
#endif
    }
    std::wostringstream istr;
    std::wstring query = L"BEGIN";
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query += L" TRANSACTION";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, 1, m_hstmt );
        result = 1;
    }
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        std::wstring tableName = table->GetTableName();
        std::wstring schemaName = table->GetSchemaName();
        std::wstring comment = table->GetTableProperties().m_comment;
        std::wstring tableOwner = table->GetTableOwner();
        unsigned long tableId = table->GetTableId();
        exist = IsTablePropertiesExist( table, errorMsg );
        if( errorMsg.size() != 0 )
            result = 1;
        else
        {
            if( exist )
            {
                command = L"UPDATE abcattbl SET abd_fhgt = ";
                command += std::to_wstring( properties.m_dataFontSize );
                command += L",\n abd_fwgt = ";
                command += std::to_wstring( properties.m_dataFontWeight );
                command += L",\n abd_fitl = '";
                command += properties.m_dataFontItalic ? L"Y" : L"N";
                command += L"',\n abd_funl = ";
                command += std::to_wstring( properties.m_dataFontUnderline ? 1 : 0 );
                command += L",\n abd_fstr = ";
                command += std::to_wstring( properties.m_dataFontStrikethrough ? 1 : 0 );
                command += L",\n abd_fchr = 1";
                command += L",\n abd_fptc = ";
                command += std::to_wstring( properties.m_dataFontPixelSize );
                command += L",\n abd_ffce = '";
                command += properties.m_dataFontName;
                command += L"',\n  abh_fhgt = ";
                command += std::to_wstring( properties.m_headingFontSize );
                command += L",\n abh_fwgt = ";
                command += std::to_wstring( properties.m_headingFontWeight );
                command += L",\n abh_fitl = '";
                command += properties.m_headingFontItalic ? L"Y" : L"N";
                command += L"',\n abh_funl = ";
                command += std::to_wstring( properties.m_headingFontUnderline ? 1 : 0 );
                command += L",\n abh_fstr = ";
                command += std::to_wstring( properties.m_headingFontStrikethrough ? 1 : 0 );
                command += L",\n abh_fchr = 1";
                command += L",\n abh_fptc = ";
                command += std::to_wstring( properties.m_headingFontPixelSize );
                command += L",\n abh_ffce = '";
                command += properties.m_headingFontName;
                command += L"',\n  abl_fhgt = ";
                command += std::to_wstring( properties.m_labelFontSize );
                command += L",\n abl_fwgt = ";
                command += std::to_wstring( properties.m_labelFontWeight );
                command += L",\n abl_fitl = '";
                command += properties.m_labelFontItalic ? L"Y" : L"N";
                command += L"',\n abl_funl = ";
                command += std::to_wstring( properties.m_labelFontUnderline ? 1 : 0 );
                comment += L",\n abl_fstr = ";
                comment += std::to_wstring( properties.m_labelFontStrikethrough ? 1 : 0 );
                command += L",\n abl_fchr = 1";
                command += L",\n abl_fptc = ";
                command += std::to_wstring( properties.m_labelFontPixelSize );
                command += L",\n abl_ffce = '";
                command += properties.m_labelFontName;
                command += L"',\n abt_cmnt = '";
                command += properties.m_comment;
                command += L"'\n WHERE abt_tnam = '";
                if( pimpl.m_subtype == L"MySQL" )
                {
                    command += schemaName;
                    command += L"/";
                    command += tableName;
                }
                else
                {
                    command += schemaName;
                    command += L".";
                    command += tableName;
                }
                command += L"' AND abt_os = ";
                command += std::to_wstring( id );
                command += L" AND abt_ownr = '";
                command += table->GetTableOwner();
                command += L"';";
            }
            else
            {
                command = L"INSERT INTO abcattbl VALUES( '";
                command += std::to_wstring( id );
                command += L", ";
                if( pimpl.m_subtype != L"MySQL" )
                {
                    command += schemaName;
                    command += L".";
                    command += tableName;
                }
                else
                {
                    command += schemaName;
                    command += L"/";
                    command += tableName;
                }
                command += L"', ";
                command += std::to_wstring( tableId );
                command += L", '";
                command += tableOwner;
                command += L"', ";
                command += std::to_wstring( properties.m_dataFontSize );
                command += L", ";
                istr << properties.m_dataFontWeight;
                command += std::to_wstring( properties.m_dataFontWeight );
                command += L", '";
                command += properties.m_dataFontItalic ? L"Y" : L"N";
                command += L"', ";
                command += std::to_wstring( properties.m_dataFontUnderline ? 1 : 0 );
                command += L", ";
                command += std::to_wstring( properties.m_dataFontStrikethrough ? 1 : 0 );
                command += L", ";
                istr << properties.m_dataFontEncoding;
                command += L"1";
                command += L", ";
                command += std::to_wstring( properties.m_dataFontPixelSize );
                command += L", '";
                command += properties.m_dataFontName;
                command += L"', ";
                command += std::to_wstring( properties.m_headingFontSize );
                command += L", ";
                command += std::to_wstring( properties.m_headingFontWeight );
                command += L", '";
                command += properties.m_headingFontItalic ? L"Y" : L"N";
                command += L"', ";
                command += std::to_wstring( properties.m_headingFontUnderline ? 1 : 0 );
                command += L", ";
                command += std::to_wstring( properties.m_headingFontStrikethrough ? 1: 0 );
                command += L", ";
                command += L"1";
                command += L", ";
                command += std::to_wstring( properties.m_headingFontPixelSize );
                command += L", '";
                command += properties.m_headingFontName;
                command += L"', ";
                command += std::to_wstring( properties.m_labelFontSize );
                command += L", ";
                command += std::to_wstring( properties.m_labelFontWeight );
                command += L", '";
                command += properties.m_labelFontItalic ? L"Y" : L"N";
                command += L"', ";
                command += std::to_wstring( properties.m_labelFontUnderline ? 1 : 0 );
                command += L", ";
                command += std::to_wstring( properties.m_labelFontStrikethrough ? 1 : 0 );
                command += L", ";
                istr << L"1";
                command += L", ";
                command += std::to_wstring( properties.m_labelFontPixelSize );
                command += L", '";
                command += properties.m_labelFontName;
                command += L"', '";
                command += properties.m_comment;
                command += L"' );";
            }
            if( !isLog )
            {
                qry.reset( new SQLWCHAR[command.length() + 2] );
                memset( qry.get(), '\0', command.length() + 2 );
                uc_to_str_cpy( qry.get(), command );
                ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, CONN_ERROR );
                    result = 1;
                }
                if( !result )
                {
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                }
                if( result == 1 )
                {
                    ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                }
                else
                {
                    ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
                ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
                m_hstmt = 0;
            }
        }
    }
    else
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    return result;
}

bool ODBCDatabase::IsTablePropertiesExist(const DatabaseTable *table, std::vector<std::wstring> &errorMsg)
{
    bool result = false;
    SQLLEN cbTableName = SQL_NTS, cbSchemaName = SQL_NTS, cbOs = SQL_NTS;
    int id;
    if( m_osId & ( 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 ) ) // Windows
        id = WINDOWS;
    else if( m_osId & ( 1 << 0 | 1 << 1 ) ) // Mac
        id = OSX;
    else // *nix
    {
#ifdef __DBGTK__
        id = GTK;
#else
        id = QT;
#endif // __DBGTK__
    }
    std::wstring query = L"SELECT 1 FROM abcattbl WHERE abt_tnam = ? AND abt_ownr = ? AND abt_os = ?;";
    std::wstring tname = L"";
    if( pimpl.m_subtype == L"MySQL" )
    {
        tname = table->GetSchemaName() + L"/";
        tname += table->GetTableName();
    }
    else
    {
        tname = table->GetSchemaName() + L".";
        tname += table->GetTableName();
    }
    std::wstring ownerName = table->GetTableOwner();
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> table_name( new SQLWCHAR[tname.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> owner_name( new SQLWCHAR[ownerName.length() + 2] );
    memset( owner_name.get(), '\0', ownerName.length() + 2 );
    memset( table_name.get(), '\0', tname.length() + 2 );
    uc_to_str_cpy( owner_name.get(), ownerName );
    uc_to_str_cpy( table_name.get(), tname );
    memset( qry.get(), '\0', query.size() + 2 );
    uc_to_str_cpy( qry.get(), query );
    SQLRETURN ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
    }
    else
    {
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tname.length(), 0, table_name.get(), 0, &cbTableName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
        else
        {
            ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, ownerName.length(), 0, owner_name.get(), 0, &cbSchemaName );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
            }
            else
            {
                ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_SHORT, SQL_BIT, 0, 0, &id, 0, &cbOs );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                }
                else
                {
                    ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                    }
                    else
                    {
                        ret = SQLExecute( m_hstmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                        }
                        else
                        {
                            ret = SQLFetch( m_hstmt );
                            if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                                result = true;
                            else if( ret != SQL_NO_DATA )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR );
                            }
                            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errorMsg, STMT_ERROR );
                            }
                            m_hstmt = 0;
                        }
                    }
                }
            }
        }
    }
    ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    return result;
}

int ODBCDatabase::GetFieldProperties(const std::wstring &tableName, const std::wstring &schemaName, const std::wstring &ownerName, const std::wstring &fieldName, TableField *field, std::vector<std::wstring> &errorMsg)
{
    int result = 0, stringCase = 0;
    double height = 0.0, width = 0.0;
    short justify = 0;
    SQLRETURN ret = SQL_SUCCESS;
    SQLHSTMT stmt = 0;
    SQLHDBC dbc = 0;
    std::wstring fieldFormat = L"";
    SQLWCHAR commentField[254], label[254], heading[254], initial[254], mask[32], *styleStyle = nullptr, pattern[32], bitmap[1], edit[32];
    unsigned short labelAlignment = 0, headingAlignment = 0;
    std::unique_ptr<SQLWCHAR[]> table( new SQLWCHAR[schemaName.length() + tableName.length() + 3] ), owner( new SQLWCHAR[ownerName.length() + 2] ), fieldNameReq( new SQLWCHAR[fieldName.length() + 2] );
    memset( table.get(), '\0', schemaName.length() + tableName.length() + 3 );
    memset( owner.get(), '\0', ownerName.length() + 2 );
    memset( fieldNameReq.get(), '\0', fieldName.length() + 2);
    if( pimpl.m_subtype == L"MySQL" )
    {
        uc_to_str_cpy( table.get(), schemaName );
        uc_to_str_cpy( table.get(), L"/" );
        uc_to_str_cpy( table.get(), tableName );
    }
    else
    {
        uc_to_str_cpy( table.get(), schemaName );
        uc_to_str_cpy( table.get(), L"." );
        uc_to_str_cpy( table.get(), tableName );
    }
    uc_to_str_cpy( owner.get(), ownerName );
    uc_to_str_cpy( fieldNameReq.get(), fieldName );
    SQLLEN cbSchemaName = SQL_NTS, cbTableName = SQL_NTS, cbFieldName = SQL_NTS, cbCommentField = SQL_NTS, cbLabelField = SQL_NTS, cbHeadingField = SQL_NTS;
    SQLLEN cbLabelAlignment = 0, cbHeadingAlignment = 0, cbJustify = 0, cbFormatName = SQL_NTS, cbFormat = SQL_NTS, cbFieldFormat = 0, cbError = SQL_NTS, cbFieldHeight = 0, cbFieldWidth = 0;
    SQLLEN cbStyleStyle = SQL_NTS, cbPattern = SQL_NTS, cbBitmap = SQL_NTS, cbInitial = SQL_NTS, cbEdit = SQL_NTS;
    SQLLEN cbFieldCase;
    SQLSMALLINT dataType, decimalDigits = 0, nullable;
    SQLULEN paramSize = 0;
    SQLWCHAR formatNameField[40], formatField[260], error[256];
    std::wstring query = L"SELECT abc_labl, abc_lpos, abc_hdr, abc_hpos, abc_itfy, abc_mask, abc_case, abc_hght, abc_wdth, abc_ptrn, abc_bmap, abc_init, abc_cmnt, abc_edit FROM abcatcol WHERE abc_tnam = ? AND abc_ownr = ? AND abc_cnam = ?;";
    std::wstring query1 = L"SELECT * FROM abcatfmt WHERE abf_type = ?";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    ret = SQLAllocHandle( SQL_HANDLE_DBC, m_env, &dbc );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, ENV_ERROR, m_env );
        result = 1;
    }
    if( !result )
    {
        SQLSMALLINT OutConnStrLen;
        ret = SQLDriverConnect( dbc, nullptr, m_connectString, SQL_NTS, nullptr, 0, &OutConnStrLen, SQL_DRIVER_NOPROMPT );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLAllocHandle( SQL_HANDLE_STMT, dbc, &stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLPrepare( stmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLDescribeParam( stmt, 1, &dataType, &paramSize, &decimalDigits, &nullable );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( stmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, paramSize, decimalDigits, table.get(), 0, &cbTableName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLDescribeParam( stmt, 2, &dataType, &paramSize, &decimalDigits, &nullable );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( stmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, paramSize, decimalDigits, owner.get(), 0, &cbSchemaName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLDescribeParam( stmt, 3, &dataType, &paramSize, &decimalDigits, &nullable );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( stmt, 3, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, paramSize, decimalDigits, fieldNameReq.get(), 0, &cbFieldName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLExecute( stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 1, SQL_C_WCHAR, &label, 254, &cbLabelField );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 2, SQL_C_SSHORT, &labelAlignment, 0, &cbLabelAlignment );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 3, SQL_C_WCHAR, &heading, 254, &cbHeadingField );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt);
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 4, SQL_C_SSHORT, &headingAlignment, 0, &cbHeadingAlignment );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 5, SQL_C_SHORT, &justify, 0, &cbJustify );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 6, SQL_C_WCHAR, &mask, 31, &cbFieldFormat );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 7, SQL_C_USHORT, &stringCase, 0, &cbFieldCase );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 8, SQL_C_DOUBLE, &height, 0, &cbFieldHeight );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 9, SQL_C_DOUBLE, &width, 0, &cbFieldWidth );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 10, SQL_C_WCHAR, &pattern, 31, &cbPattern );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 11, SQL_C_WCHAR, &bitmap, 1, &cbBitmap );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 12, SQL_C_WCHAR, &initial, 254, &cbInitial );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 13, SQL_C_WCHAR, &commentField, 254, &cbCommentField );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 14, SQL_C_WCHAR, &edit, 31, &cbEdit );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFetch( stmt );
        if( ret == SQL_NO_DATA )
        {
            field->GetFieldProperties().m_comment = L"";
            field->GetFieldProperties().m_heading.m_label = fieldName;
            field->GetFieldProperties().m_heading.m_heading = fieldName;
            field->GetFieldProperties().m_heading.m_labelAlignment = 0;
            field->GetFieldProperties().m_heading.m_headingAlignment = 1;
            field->GetFieldProperties().m_display.m_justify = 0;
            field->GetFieldProperties().m_display.m_format = L"";
            field->GetFieldProperties().m_display.m_stringCase = 0;
            field->GetFieldProperties().m_display.m_width = 0;
            field->GetFieldProperties().m_display.m_height = 0;
            field->GetFieldProperties().m_validations.m_initial = L"";
            field->GetFieldProperties().m_validations.m_validator = L"";
            field->GetFieldProperties().m_display.m_picture = false;
            field->GetFieldProperties().m_validations.m_fieldName = fieldName;
            field->GetFieldProperties().m_styles.m_style = L"";
            field->GetFieldProperties().m_tag = fieldName;
        }
        else if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
        else if( ret != SQL_NO_DATA )
        {
            std::wstring comment, lbl, head, pat, bmp, initialValue, editProp;
            str_to_uc_cpy( comment, commentField );
            str_to_uc_cpy( lbl, label );
            str_to_uc_cpy( head, heading );
            str_to_uc_cpy( fieldFormat, mask );
            str_to_uc_cpy( pat, pattern );
            str_to_uc_cpy( bmp, bitmap );
            str_to_uc_cpy( initialValue, initial );
            str_to_uc_cpy( editProp, edit );
            field->GetFieldProperties().m_comment = comment;
            field->GetFieldProperties().m_heading.m_label = lbl;
            field->GetFieldProperties().m_heading.m_heading = head;
            field->GetFieldProperties().m_heading.m_labelAlignment = labelAlignment;
            field->GetFieldProperties().m_heading.m_headingAlignment = headingAlignment;
            field->GetFieldProperties().m_display.m_justify = justify;
            field->GetFieldProperties().m_display.m_format = fieldFormat;
            field->GetFieldProperties().m_display.m_picture = bmp[0] == 'Y' ? true : false;
            field->GetFieldProperties().m_display.m_stringCase = stringCase;
            field->GetFieldProperties().m_display.m_width = width;
            field->GetFieldProperties().m_display.m_height = height;
            field->GetFieldProperties().m_validations.m_validator = pat;
            field->GetFieldProperties().m_validations.m_fieldName = fieldName;
            field->GetFieldProperties().m_validations.m_initial = initialValue;
            field->GetFieldProperties().m_styles.m_style = editProp;
            field->GetFieldProperties().m_tag = fieldName;
        }
    }
    if( result == 1 )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_COMMIT );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR, dbc );
        result = 1;
    }
    ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR, stmt );
        result = 1;
    }
    stmt = 0;
    if( !result )
    {
        qry.reset( new SQLWCHAR[query1.length() + 2] );
        memset( qry.get(), '\0', query1.length() + 2 );
        uc_to_str_cpy( qry.get(), query1 );
        ret = SQLAllocHandle( SQL_HANDLE_STMT, dbc, &stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLPrepare( stmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    int type;
    if( !result )
    {
        if( field->GetFieldType() == L"date" )
            type = 82;
        if( field->GetFieldType() == L"datetime" ||
            field->GetFieldType() == L"datetime2" ||
            field->GetFieldType() == L"smalldatetime" ||
            field->GetFieldType() == L"timestamp" )
            type = 84;
        if( field->GetFieldType() == L"real" ||
            field->GetFieldType() == L"float" ||
            field->GetFieldType() == L"numeric" )
            type = 81;
        if( field->GetFieldType() == L"money" )
            type = 81;
        else
            type = 80;
        field->GetFieldProperties().m_display.m_formats[type].clear();
        ret = SQLBindParameter( stmt, 1, SQL_PARAM_INPUT, SQL_C_SSHORT, SQL_TINYINT, 0, 0, &type, 0, &cbTableName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLExecute( stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 1, SQL_C_WCHAR, &formatNameField, 40, &cbFormatName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( stmt, 2, SQL_C_WCHAR, &formatField, 254, &cbFormat );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        for( ret = SQLFetch( stmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( stmt ) )
        {
            std::wstring formatName, format;
            str_to_uc_cpy( formatName, formatNameField );
            str_to_uc_cpy( format, formatField );
            if( fieldFormat == formatName )
                field->GetFieldProperties().m_display.m_formats[type].push_back( std::make_pair( formatName, format ) );
            else
                field->GetFieldProperties().m_display.m_formats[type].push_back( std::make_pair( formatName, format ) );
            formatName = L"";
            format = L"";
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
        stmt = 0;
    }
    if( !result )
    {
        ret = SQLDisconnect( dbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_DBC, dbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
        stmt = 0;
    }
    return result;
}

int ODBCDatabase::GetFieldProperties (const std::wstring &table, TableField *field, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    result = GetFieldProperties( table, field->GetSchemaName(), field->GetOwnerName(), field->GetFieldName(), field, errorMsg );
    return result;
}

int ODBCDatabase::ApplyForeignKey(std::wstring &command, const std::wstring &keyName, DatabaseTable &tableName, const std::vector<std::wstring> &foreignKeyFields, const std::wstring &refTableName, const std::vector<std::wstring> &refKeyFields, int deleteProp, int updateProp, bool logOnly, std::vector<FKField *> &newFK, bool isNew, int, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query = L"ALTER TABLE ";
    query += tableName.GetSchemaName() + L"." + tableName.GetTableName() + L" ";
    query += L"ADD CONSTRAINT " + keyName + L" ";
    query += L"FOREIGN KEY(";
    std::vector<std::wstring> origFields, refFields;
    for( std::vector<FKField *>::const_iterator it1 = newFK.begin(); it1 < newFK.end(); it1++ )
    {
        query += (*it1)->GetOriginalFieldName();
        if( it1 == newFK.end() - 1 )
            query += L") ";
        else
            query += L",";
        origFields.push_back( (*it1)->GetOriginalFieldName() );
    }
    if( newFK.size() > 0 )
        query += L"REFERENCES " + newFK.at ( 0 )->GetReferencedTableName() + L"(";
    for( std::vector<FKField *>::const_iterator it1 = newFK.begin(); it1 < newFK.end(); it1++ )
    {
        query += (*it1)->GetReferencedFieldName();
        if( it1 == newFK.end() - 1 )
            query += L") ";
        else
            query += L",";
        refFields.push_back( (*it1)->GetReferencedFieldName() );
    }
    query += L"ON DELETE ";
    FK_ONUPDATE updProp = NO_ACTION_UPDATE;
    FK_ONDELETE delProp = NO_ACTION_DELETE;
    switch( deleteProp )
    {
    case 0:
        query += L"NO ACTION ";
        delProp = NO_ACTION_DELETE;
        break;
    case 1:
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            query += L"NO ACTION ";
            delProp = NO_ACTION_DELETE;
        }
        else
        {
            query += L"RESTRICT ";
            delProp = RESTRICT_DELETE;
        }
        break;
    case 2:
        query += L"CASCADE ";
        delProp = CASCADE_DELETE;
        break;
    case 3:
        query += L"SET NULL ";
        delProp = SET_NULL_DELETE;
        break;
    case 4:
        query += L"SET DEFAULT ";
        delProp = SET_DEFAULT_DELETE;
        break;
    }
    query += L"ON UPDATE ";
    switch( updateProp )
    {
    case 0:
        query += L"NO ACTION";
        updProp = NO_ACTION_UPDATE;
        break;
    case 1:
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            query += L"NO ACTION ";
            updProp = NO_ACTION_UPDATE;
        }
        else
        {
            query += L"RESTRICT ";
            updProp = RESTRICT_UPDATE;
        }
        query += L"RESTRICT";
        updProp = RESTRICT_UPDATE;
        break;
    case 2:
        query += L"CASCADE";
        updProp = CASCADE_UPDATE;
        break;
    case 3:
        query += L"SET NULL";
        updProp = SET_NULL_UPDATE;
        break;
    case 4:
        query += L"SET DEFAULT";
        updProp = SET_DEFAULT_UPDATE;
        break;
    }
    // TODO Will need to be reimplemented later
//    if( !isNew )
//        result = DropForeignKey( command, &tableName, keyName, logOnly, errorMsg );
    if( !result )
    {
        if( !logOnly && !newFK.empty() )
        {
            SQLRETURN ret;
            SQLWCHAR *qry = nullptr;
            ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
            if( !result )
            {
                qry = new SQLWCHAR[query.length() + 2];
                memset( qry, '\0', query.size() + 2 );
                uc_to_str_cpy( qry, query );
                ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                std::map<unsigned long, std::vector<FKField *> > fKeys = tableName.GetForeignKeyVector();
                unsigned long size = fKeys.size();
                for( unsigned int i = 0; i < foreignKeyFields.size(); i++ )
                    fKeys[size].push_back( new FKField( i, keyName, L"", tableName.GetTableName(), foreignKeyFields.at( i ), L"", refTableName, refKeyFields.at( i ), origFields, refFields, updProp, delProp ) );
            }
            if( result == 1 )
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            else
            {
                ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
            delete[] qry;
            qry = nullptr;
        }
        else if( logOnly )
        {
            command = query;
        }
    }
    return result;
}

int ODBCDatabase::DeleteTable(const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLWCHAR *qry = nullptr;
    std::wstring query = L"DROP TABLE ";
    query += tableName;
    SQLRETURN ret;
    ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        qry = new SQLWCHAR[query.length() + 2];
        memset( qry, '\0', query.length() + 2 );
        uc_to_str_cpy( qry, query );
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( result == 1 )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, 2, m_hstmt );
        result = 1;
    }
    m_hstmt = 0;
    delete[] qry;
    qry = nullptr;
    return result;
}

int ODBCDatabase::SetFieldProperties(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, const FieldProperties &props, bool isLogOnly, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLRETURN res = SQL_SUCCESS;
    std::wstring subquery1 = L"", subquery2 = L"";
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        subquery1 = L"OBJECT_ID( '" + schemaName + L"." + tableName + L"' )";
        subquery2 = L"SELECT column_id FROM sys.columns WHERE object_id = OBJECT_ID( '";
        subquery2 += schemaName + L"." + tableName + L"' ) AND name = '";
        subquery2 += fieldName + L"'";
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        subquery1 = L"SELECT '" + schemaName + L"." + tableName + L"'::regclass::oid AS table_id";
        subquery2 = L"SELECT attnum FROM pg_attribute WHERE attrelid = '";
        subquery2 += schemaName + L"." + tableName + L"'::regclass AND attname = '" + fieldName + L"'";
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        subquery1 = L"SELECT table_id FROM information_schema.innodb_tables WHERE name = '" + pimpl.m_dbName + L"/" + tableName;
        subquery2 = L"SELECT 0";
    }
    bool exist = IsFieldPropertiesExist( schemaName, tableName, ownerName, fieldName, errorMsg );
    std::wstring tempTableName = schemaName;
    if( pimpl.m_subtype == L"MySQL" )
        tempTableName += L"/";
    else
        tempTableName += L".";
    tempTableName += tableName;
    if( !exist )
    {
        command = L"INSERT INTO abcatcol(abc_tnam, abc_tid, abc_ownr, abc_cnam, abc_cid, abc_labl, abc_lpos, abc_hdr, abc_hpos, abc_itfy, abc_mask, abc_case, abc_hght, abc_wdth, abc_ptrn, abc_bmap, abc_init, abc_cmnt, abc_edit, abc_tag) VALUES(";
        command += L"'" + tempTableName + L"'";
        command += L", (" + subquery1 + L"), '" + ownerName + L"'";
        command += L", '" + fieldName + L"', (" + subquery2;
        command += L"), '" + props.m_heading.m_label + L"'";
        command += L", " + std::to_wstring( props.m_heading.m_labelAlignment );
        command += L", '" + props.m_heading.m_heading  + L"'";
        command += L", " + std::to_wstring( props.m_heading.m_headingAlignment );
        command += L", " + std::to_wstring( props.m_display.m_justify );
        command += L", '" + props.m_display.m_format + L"'";
        command += L", " + std::to_wstring( props.m_display.m_stringCase );
        command += L", " + std::to_wstring( props.m_display.m_height );
        command += L", " + std::to_wstring( props.m_display.m_width );
        command += L", '" + props.m_display.m_format + L"'";
        std::wstring temp = props.m_display.m_picture ? L"'1'" : L"'0'";
        command += L", " + temp;
        command += L", '" + props.m_validations.m_initial + L"'";
        command += L", '" + props.m_comment + L"'";
        command += L", '" + props.m_styles.m_style + L"'";
        command += L", '" + fieldName + L"')";
    }
    else
    {
        command = L"UPDATE abcatcol SET abc_labl = '";
        command += props.m_heading.m_label + L"', abc_lpos = ";
        command += std::to_wstring( props.m_heading.m_labelAlignment ) + L", abc_hdr = '";
        command += props.m_heading.m_heading + L"', abc_hpos = ";
        command += std::to_wstring( props.m_heading.m_headingAlignment ) + L", abc_itfy = ";
        command += std::to_wstring( props.m_display.m_justify ) + L", abc_mask = '";
        command += props.m_display.m_format + L"', abc_case = ";
        command += std::to_wstring( props.m_display.m_stringCase ) + L", abc_hght = ";
        command += std::to_wstring( props.m_display.m_height ) + L", abc_wdth = ";
        command += std::to_wstring( props.m_display.m_width ) + L", abc_ptrn = '";
        command += props.m_display.m_format + L"', abc_bmap = ";
        std::wstring temp = props.m_display.m_picture ? L"'1'" : L"'0'";
        command += temp + L", abc_init = '";
        command += props.m_validations.m_initial + L"', abc_cmnt = '";
        command += props.m_comment + L"', abc_edit = '";
        command += props.m_styles.m_style + L"', abc_tag = '";
        command += fieldName + L"' ";
        command += L"WHERE abc_tnam = '";
        command += tempTableName + L"' AND abc_ownr = '";
        command += ownerName + L"' AND abc_cnam = '";
        command += fieldName + L"'";
    }
    if( !isLogOnly )
    {
        res = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( res != SQL_SUCCESS && res != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !isLogOnly && !result )
    {
        SQLWCHAR *query = new SQLWCHAR[command.length() + 2];
        memset( query, '\0', command.length() + 2 );
        uc_to_str_cpy( query, command );
        res = SQLExecDirect( m_hstmt, query, SQL_NTS );
        if( res != SQL_SUCCESS && res != SQL_SUCCESS_WITH_INFO && res != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        delete[] query;
        query = nullptr;
    }
    if( !isLogOnly )
    {
        if( result == 1 )
        {
            res = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        else
        {
            res = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
        }
        if( res != SQL_SUCCESS && res != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !isLogOnly && !result )
    {
        res = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( res != SQL_SUCCESS && res != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            res = 1;
        }
        m_hstmt = 0;
    }
    return res;
}

int ODBCDatabase::GetTableId(const std::wstring &UNUSED(catalog), const std::wstring &schemaName, const std::wstring &tableName, long &tableId, std::vector<std::wstring> &errorMsg)
{
    SQLSMALLINT dataType[2], decimalDigit[2], nullable[2];
    SQLULEN parameterSize[2];
    SQLLEN cbName, cbTableName = SQL_NTS, cbSchemaName = SQL_NTS;
    int result = 0;
    std::wstring query;
    if( pimpl.m_subtype == L"Microsoft SQL Server" || pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query = L"SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND o.name = ? AND s.name = ?";
//        query = L"SELECT object_id FROM sys.objects o, sys.schemas s WHERE s.schema_id = o.schema_id AND o.name = 'abcatcol' AND s.name = 'dbo';";
    if( pimpl.m_subtype == L"PostgreSQL" )
        query = L"SELECT c.oid FROM pg_class c, pg_namespace nc WHERE nc.oid = c.relnamespace AND c.relname = ? AND nc.nspname = ?;";
    if( pimpl.m_subtype == L"MySQL" )
    {
        if( pimpl.m_versionMajor >= 8 )
            query = L"SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?;";
        else
            query = L"SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?;";
    }
    if( pimpl.m_subtype == L"Oracle" )
        query = L"SELECT object_id FROM all_objects WHERE object_name = UPPER(?) AND owner = UPPER(?)";
    if( pimpl.m_subtype == L"Sybase SQL Anywhere" )
        query = L"SELECT id FROM dbo.sysobjects WHERE name = ?";
    if( pimpl.m_subtype == L"SQL Anywhere" )
        query = L"SELECT table_id FROM sys.systable t, sys.sysuserperm u WHERE t.creator = u.user_id AND t.table_name = ? AND u.user_name = ?";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> tname( new SQLWCHAR[tableName.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> sname( new SQLWCHAR[schemaName.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    memset( tname.get(), '\0', tableName.length() + 2 );
    memset( sname.get(), '\0', schemaName.length() + 2);
    uc_to_str_cpy( qry.get(), query );
    uc_to_str_cpy( sname.get(), schemaName );
    uc_to_str_cpy( tname.get(), tableName );
    auto dbName = new SQLWCHAR[pimpl.m_dbName.length() + 2];
    memset( dbName, '\0', pimpl.m_dbName.length() + 2 );
    uc_to_str_cpy( dbName, pimpl.m_dbName );
    auto retcode = SQLSetConnectAttr( m_hdbc, SQL_ATTR_CURRENT_CATALOG, dbName, SQL_NTS );
    delete[]  dbName;
    dbName = nullptr;
    if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        retcode = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLDescribeParam( m_hstmt, 1, &dataType[0], &parameterSize[0], &decimalDigit[0], &nullable[0] );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, dataType[0], parameterSize[0], decimalDigit[0], tname.get(), 0, &cbTableName );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result  )
    {
        retcode = SQLDescribeParam( m_hstmt, 2, &dataType[1], &parameterSize[1], &decimalDigit[1], &nullable[1] );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, dataType[1], parameterSize[1], decimalDigit[1], sname.get(), 0, &cbSchemaName );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLExecute( m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &tableId, 100, &cbName );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLFetch( m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO && retcode != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        else if( retcode == SQL_NO_DATA )
            tableId = 0;
    }
    if( result == 1 )
    {
        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( m_hstmt )
    {
        retcode = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::GetTableOwner(const std::wstring &UNUSED(catalog), const std::wstring &schemaName, const std::wstring &tableName, std::wstring &tableOwner, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLLEN cbTableName = SQL_NTS, cbSchemaName = SQL_NTS;
    SQLWCHAR *owner = nullptr;
    SQLSMALLINT dataType[2], decimalDigits[2], nullable[2];
    SQLULEN paramSize[2];
    SQLSMALLINT nameBufLength, dataTypePtr, decimalDigitsPtr, isNullable;
    SQLULEN columnSizePtr = 0;
    SQLLEN cbTableOwner;
    std::wstring query;
    std::unique_ptr<SQLWCHAR[]> table_name( new SQLWCHAR[tableName.length() + 2] );
    std::unique_ptr<SQLWCHAR[]> schema_name( new SQLWCHAR[schemaName.length() + 2] );
    memset( table_name.get(), '\0', tableName.length() + 2 );
    memset( schema_name.get(), '\0', schemaName.length() + 2 );
    uc_to_str_cpy( table_name.get(), tableName );
    uc_to_str_cpy( schema_name.get(), schemaName );
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query = L"SELECT cast(su.name AS nvarchar(128)) FROM sysobjects so, sysusers su, sys.tables t, sys.schemas s WHERE so.uid = su.uid AND t.object_id = so.id AND t.schema_id = s.schema_id AND so.name = ? AND s.name = ?;";
    if( pimpl.m_subtype == L"PostgreSQL" )
        query = L"SELECT u.usename FROM pg_class c, pg_user u, pg_namespace n WHERE n.oid = c.relnamespace AND u.usesysid = c.relowner AND relname = ? AND n.nspname = ?";
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" || pimpl.m_subtype == L"Sybase SQL Anywhere" )
        query = L"SELECT su.name FROM sysobjects so, sysusers su WHERE su.uid = so.uid AND so.name = ?";
    if( pimpl.m_subtype == L"SQL Anywhere" )
        query = L"SELECT u.user_name FROM sys.systab t, sys.sysuser u, WHERE t.creator = u.user_id AND t.table_name = ? AND u.user_name = ?;";
    if( pimpl.m_subtype == L"MySQL" )
    {
        odbc_pimpl->m_currentTableOwner = L"";
        tableOwner = L"";
        return result;
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        odbc_pimpl->m_currentTableOwner = schemaName;
        tableOwner = schemaName;
        return result;
    }
    auto retcode = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    if( !result )
    {
        retcode = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLDescribeParam( m_hstmt, 1, &dataType[0], &paramSize[0], &decimalDigits[0], &nullable[0] );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, dataType[0], paramSize[0], decimalDigits[0], table_name.get(), 0, &cbTableName );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result && ( pimpl.m_subtype != L"Sybase SQL Anywhere" && pimpl.m_subtype != L"ASE" && pimpl.m_subtype != L"Sybase" && pimpl.m_subtype != L"Adaptive Server Enterprise" ) )
    {
        retcode = SQLDescribeParam( m_hstmt, 2, &dataType[1], &paramSize[1], &decimalDigits[1], &nullable[1] );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result && ( pimpl.m_subtype != L"Sybase SQL Anywhere" && pimpl.m_subtype != L"ASE" && pimpl.m_subtype != L"Sybase" && pimpl.m_subtype != L"Adaptive Server Enterprise" ) )
    {
        retcode = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, dataType[1], paramSize[1], decimalDigits[1], schema_name.get(), 0, &cbSchemaName );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLExecute( m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLDescribeCol( m_hstmt, 1, NULL, 0, &nameBufLength, &dataTypePtr, &columnSizePtr, &decimalDigitsPtr, &isNullable );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        owner = new SQLWCHAR[columnSizePtr + 1];
        retcode = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, owner, columnSizePtr, &cbTableOwner );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        retcode = SQLFetch( m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO && retcode != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( retcode == SQL_SUCCESS || retcode == SQL_SUCCESS_WITH_INFO )
            str_to_uc_cpy( odbc_pimpl->m_currentTableOwner, owner );
        if( retcode == SQL_NO_DATA )
            odbc_pimpl->m_currentTableOwner = schemaName;
    }
    if( result == 1 )
    {
        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    }
    if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    retcode = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    m_hstmt = 0;
    delete[] owner;
    owner = nullptr;
    return result;
}

void ODBCDatabase::SetFullType(TableField *field)
{
    std::wostringstream ss;
    std::wstring fieldType = field->GetFieldType();
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        if( fieldType == L"bigint" || fieldType == L"bit" || fieldType == L"int" || fieldType == L"smallint" || fieldType == L"tinyint" || fieldType == L"date" || fieldType == L"datetime" || fieldType == L"smalldatetime" || fieldType == L"text" || fieldType == L"image" || fieldType == L"ntext" )
            field->SetFullType( fieldType );
        if( fieldType == L"decimal" || fieldType == L"numeric" )
        {
            std::wstring type = fieldType + L"(";
            ss << field->GetFieldSize();
            type += ss.str();
            ss.clear();
            ss.str( L"" );
            type += L",";
            ss << field->GetPrecision();
            type += ss.str();
            type += L")";
            field->SetFullType( type );
        }
        if( fieldType == L"float" || fieldType == L"real" || fieldType == L"datetime2" || fieldType == L"datetimeoffset" || fieldType == L"time" || fieldType == L"char" || fieldType == L"varchar" || fieldType == L"binary" || fieldType == L"varbinary" )
        {
            std::wstring type = fieldType + L"(";
            ss << field->GetFieldSize();
            type += ss.str();
            ss.clear();
            ss.str( L"" );
            type += L")";
        }
    }
}

int ODBCDatabase::GetServerVersion(std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query;
    unsigned long versionMajor = 0, versionMinor = 0;
    SQLLEN cbVersion = SQL_NTS;
    SQLWCHAR version[1024];
    if( pimpl.m_subtype == L"Microsoft SQL Server" ) // MS SQL SERVER
    {
        query = L"SELECT SERVERPROPERTY('productversion') AS version, COALESCE(SERVERPROPERTY('ProductMajorVersion'), PARSENAME(CAST(SERVERPROPERTY('productversion') AS varchar(20)), 4)) AS major, COALESCE(SERVERPROPERTY('ProductMinorVersion'), PARSENAME(CAST(SERVERPROPERTY('productversion') AS varchar(20)), 3)) AS minor;";
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        query = L"SELECT version(), LEFT( version(), LOCATE( '.', version() ) - 1 ) AS major, LEFT( SUBSTR( version(), LOCATE( '.', version() ) + 1 ), LOCATE( '.', SUBSTR( version(), LOCATE( '.', version() ) + 1 ) ) - 1 ) AS minor;";
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        query = L"SELECT version() AS version, split_part( split_part( version(), ' ', 2 ) , '.', 1 ) AS major, split_part( split_part( version(), ' ', 2 ), '.', 2 ) AS minor;";
    }
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
    {
        query = L"SELECT @@version_number AS version, @@version_as_integer / 1000000 AS major, ( @@version_as_integer / 1000 - ((@@version_as_integer / 1000000)*1000) ) / 100 AS minor;";
    }
    if( pimpl.m_subtype == L"Sybase SQL Anywhere" || pimpl.m_subtype == L"SQL Anywhere" )
    {
        query = L"SELECT PROPERTY('productversion') AS version";
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        query = L"SELECT version FROM v$instance";
    }
    if( pimpl.m_subtype != L"ACCESS" )
    {
        SQLRETURN retcode = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        else
        {
            std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
            memset( qry.get(), '\0', query.length() + 2 );
            uc_to_str_cpy( qry.get(), query );
            retcode = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                retcode = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &version, 1024, &cbVersion );
                if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
			}
            if( !result )
            {
                if( pimpl.m_subtype != L"Sybase SQL Anywhere" && pimpl.m_subtype != L"SQL Anywhere" && pimpl.m_subtype != L"Oracle" )
                {
                    retcode = SQLBindCol( m_hstmt, 2, SQL_C_SLONG, &versionMajor, 0, 0 );
                    if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
				}
                if( !result )
                {
                    retcode = SQLBindCol( m_hstmt, 3, SQL_C_SLONG, &versionMinor, 0, 0 );
                    if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
				}
			}
            if( !result )
            {
                retcode = SQLFetch( m_hstmt );
                if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
			}
			if( !result )
            {
                if( pimpl.m_subtype != L"Sybase SQL Anywhere" && pimpl.m_subtype != L"SQL Anywhere" && pimpl.m_subtype != L"Oracle" )
                {
                    str_to_uc_cpy( pimpl.m_serverVersion, version );
                    pimpl.m_versionMajor = (int) versionMajor;
                    pimpl.m_versionMinor = (int) versionMinor;
                }
                else
                {
                    std::wstring temp;
                    str_to_uc_cpy( temp, version );
                    pimpl.m_serverVersion = temp;
                    pimpl.m_versionMajor = std::stoi( temp.substr( 0, temp.find( '.' ) ) );
                    temp = temp.substr( temp.find( '.' ) + 1 );
                    pimpl.m_versionMinor = std::stoi( temp.substr( 0, temp.find( '.' ) ) );
                    temp = temp.substr( temp.find( '.' ) + 1 );
                    pimpl.m_versionRevision = std::stoi( temp.substr( 0, temp.find( '.' ) ) );
                }
            }
            if( result == 1 )
            {
                retcode = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            else
            {
                retcode = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            }
            if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR );
                result = 1;
            }
            retcode = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
        int bufferSize = 1024;
        std::wstring clientVersion;
        memset( version, '\0', 1024 );
        retcode = SQLGetInfo( m_hdbc, SQL_DRIVER_VER, version, 1024, (SQLSMALLINT *) &bufferSize );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 2 );
            result = 1;
        }
        else
		{
            str_to_uc_cpy( clientVersion, version );
            pimpl.m_clientVersionMajor = stoi( clientVersion.substr( 0, clientVersion.find( L'.' ) ) );
            auto temp = clientVersion.substr( clientVersion.find( L'.' ) + 1 );
            pimpl.m_clientVersionMinor = stoi( temp.substr( 0, temp.find( L'.' ) ) );;
		}
    }
    return result;
}

int ODBCDatabase::CreateIndexesOnPostgreConnection(std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    return result;
}

int ODBCDatabase::DropForeignKey(std::wstring &command, DatabaseTable *tableName, const std::wstring &keyName, bool logOnly, const std::vector<FKField *> &foreignKey, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query;
    query = L"ALTER TABLE ";
    query += tableName->GetSchemaName() + L"." + tableName->GetTableName() + L" ";
    if( pimpl.m_subtype == L"Microsoft SQL Server" || pimpl.m_subtype == L"PostgreSQL" || pimpl.m_subtype == L"Oracle" )
        query += L"DROP CONSTRAINT ";
    if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query += L"DROP FOREIGN KEY ";
    query += keyName;
    if( !logOnly )
    {
        SQLRETURN ret;
        SQLWCHAR *qry = nullptr;
        ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        if( !result )
        {
            qry = new SQLWCHAR[query.length() + 2];
            memset( qry, '\0', query.size() + 2 );
            uc_to_str_cpy( qry, query );
            ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( result == 1 )
        {
            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        else
        {
            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
        }
        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
        delete[] qry;
        qry = nullptr;
    }
    else
    {
        command = query;
    }
    if( !result )
    {
        tableName->DropForeignKey( keyName );
    }
    return result;
}

int ODBCDatabase::NewTableCreation(std::vector<std::wstring> &errorMsg)
{
    SQLHDBC dbc;
    SQLWCHAR outConnect[1024];
    auto isConnected = false;
    std::unique_ptr<SQLWCHAR[]> command( new SQLWCHAR[1024] );
    int result = 0, ret;
    if( !m_isConnected )
        return result;
    SQLSMALLINT OutConnStrLen;
    SQLHSTMT stmt = 0;
    std::wstring query, query1, strCommand;
    unsigned int count = 0;
    if( pimpl.m_connectString[0] == '\0' )
        return 0;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        query = L"SELECT TOP 1 convert(xml, message_body) FROM EventNotificationQueue;";
        query1 = L"RECEIVE TOP( 1 ) convert(xml, message_body) FROM EventNotificationQueue;";
    }
    if( pimpl.m_subtype == L"PostgreSQL" || pimpl.m_subtype == L"MySQL" )
    {
        query = L"SELECT count(*) FROM information_schema.tables";
        query1 = L"SELECT table_schema, table_name FROM information_schema.table ;";
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        query = L"SELECT count(*) FROM all_tables;";
        query1 = L"SELECT owner, table_name FROM all_tables;";
    }
    ret = SQLAllocHandle( SQL_HANDLE_DBC, m_env, &dbc );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, ENV_ERROR );
        result = 1;
    }
    ret = SQLSetConnectAttr( dbc, SQL_LOGIN_TIMEOUT, (SQLPOINTER)50, 0 );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
    {
        GetErrorMessage( errorMsg, 2 );
        result = 1;
    }
    if( !result )
    {
        ret = SQLDriverConnect( dbc, m_handle, m_connectString, SQL_NTS, outConnect, 1024, &OutConnStrLen, SQL_DRIVER_NOPROMPT );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
        else
            isConnected = true;
    }
    if( !result )
    {
        ret = SQLAllocHandle( SQL_HANDLE_STMT, dbc, &stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
        memset( qry.get(), '\0', query.length() + 2 );
        uc_to_str_cpy( qry.get(), query );
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            ret = SQLExecDirect( stmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                result = 1;
            }
            if( !result )
            {
                ret = SQLFetch( stmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA  )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                    result = 1;
                }
            }
            if( !result && ret != SQL_NO_DATA )
            {
                SQLLEN indicator;
                ret = SQLGetData( stmt, 1, SQL_C_WCHAR, command.get(), 1024, &indicator );
                while( ret == SQL_SUCCESS_WITH_INFO )
                {
                    str_to_uc_cpy( strCommand, command.get() );
                    if( indicator == SQL_NO_TOTAL )
                        indicator = 1024;
                    memset( command.get(), '\0', 1024 );
                    ret = SQLGetData( stmt, 1, SQL_C_WCHAR, command.get(), 1024, &indicator );
                    count++;
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLAllocHandle( SQL_HANDLE_STMT, dbc, &stmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                    result = 1;
                }
            }
            if( !result )
            {
                qry.reset( new SQLWCHAR[query1.length() + 2] );
                memset( qry.get(), '\0', query1.length() + 2 );
                uc_to_str_cpy( qry.get(), query1 );
                ret = SQLExecDirect( stmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                    result = 1;
                }
            }
        }
/*        else
        {
            ret = SQLPrepare( stmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
        if( !result )
        {
            ret = SQLExecute( stmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                result = 1;
            }
        }
        if( !result )
        {
            SQLLEN indicator;
            ret = SQLBindCol( stmt, 1, SQL_C_LONG, &count, 0, &indicator );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( stmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                result = 1;
            }
        }
        delete[] qry;
        qry = nullptr;
        if( result == 1 )
        {
            result = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_ROLLBACK );
        }
        else
        {
            result = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_ROLLBACK );
        }
        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
        ret = 0;
        if( count != m_numOfTables )
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, dbc, &stmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, CONN_ERROR, dbc );
                result = 1;
            }
            else
            {
                SQLTablesDataBinding *catalog = (SQLTablesDataBinding *) malloc( 5 * sizeof( SQLTablesDataBinding ) );
                SQLWCHAR *catalogName = nullptr, *schemaName = nullptr, *tableName = nullptr;
                std::wstring cat, schema, table;
                auto catalogDB = new SQLWCHAR[pimpl.m_dbName.length() + 2];
                memset( catalogDB, '\0', pimpl.m_dbName.length() + 2 );
                uc_to_str_cpy( catalogDB, pimpl.m_dbName );
                for( int i = 0; i < 5; i++ )
                {
                    catalog[i].TargetType = SQL_C_WCHAR;
                    catalog[i].BufferLength = ( bufferSize + 1 );
                    catalog[i].TargetValuePtr = malloc( sizeof( unsigned char ) * catalog[i].BufferLength );
                    ret = SQLBindCol( stmt, (SQLUSMALLINT) i + 1, catalog[i].TargetType, catalog[i].TargetValuePtr, catalog[i].BufferLength, &( catalog[i].StrLen_or_Ind ) );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                        result = 1;
                        break;
                    }
                }
                if( !result )
                {
                    std::map<std::wstring, std::vector<TableDefinition> > temp;
                    ret = SQLTables( stmt, catalogDB, SQL_NTS, NULL, 0, NULL, 0, NULL, 0 );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                        result = 1;
                    }
                    else
                    {
                        for( ret = SQLFetch( stmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( stmt ) )
                        {
                            if( catalog[0].StrLen_or_Ind != SQL_NULL_DATA )
                                catalogName = (SQLWCHAR *) catalog[0].TargetValuePtr;
                            if( catalog[1].StrLen_or_Ind != SQL_NULL_DATA )
                                schemaName = (SQLWCHAR *) catalog[1].TargetValuePtr;
                            if( catalog[2].StrLen_or_Ind != SQL_NULL_DATA )
                                tableName = (SQLWCHAR *) catalog[2].TargetValuePtr;
                            cat = L"";
                            schema = L"";
                            table = L"";
                            str_to_uc_cpy( cat, catalogName );
                            str_to_uc_cpy( schema, schemaName );
                            str_to_uc_cpy( table, tableName );
                            if( schema == L"" && cat != L"" )
                            {
                                schema = cat;
                                copy_uc_to_uc( schemaName, catalogName );
                            }
                            schema = cat + L"." + schema;
                            if( pimpl.m_tableDefinitions.find( cat ) != pimpl.m_tableDefinitions.end() )
                                temp[cat].push_back( TableDefinition( cat, schema, table ) );
                            count++;
                        }
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            std::lock_guard<std::mutex> locker( GetTableVector().my_mutex );
                            pimpl.m_tableDefinitions.clear();
                            pimpl.m_tableDefinitions = temp;
                            m_numOfTables = count;
                        }
                        if( result == 1 )
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_ROLLBACK );
                        }
                        else
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, dbc, SQL_ROLLBACK );
                        }
                        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
                            result = 1;
                        }
                        ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
                            result = 1;
                        }
                        stmt = 0;
                    }
                    for( int i = 0; i < 5; i++ )
                    {
                        free( catalog[i].TargetValuePtr );
                         catalog[i].TargetValuePtr = nullptr;
                    }
                    free( catalog );
                    catalog = nullptr;
                }
                delete[] catalogDB;
                catalogDB = nullptr;
            }
        }*/
    }
    if( stmt != 0 )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, stmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR, stmt );
            result = 1;
        }
        stmt = 0;
    }
    if( isConnected )
    {
        ret = SQLDisconnect( dbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR, dbc );
            result = 1;
        }
    }
    ret = SQLFreeHandle( SQL_HANDLE_DBC, dbc );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR, dbc );
        result = 1;
    }
    return result;
}

int ODBCDatabase::AddDropTable(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, bool tableAdded, std::vector<std::wstring> &errors)
{
    SQLRETURN ret = SQL_SUCCESS;
    std::unique_ptr<SQLWCHAR[]> table_name( new SQLWCHAR[tableName.length() + 2] ), schema_name( new SQLWCHAR[schemaName.length() + 2] ), catalog_name( new SQLWCHAR[catalog.size() + 2] );
    std::wstring owner;
    std::vector<std::wstring> autoinc_fields, indexes;
    std::wstring query4, query = L"";
    int result = 0;
    std::vector<TableField *> fields;
    std::wstring fieldName, fieldType, defaultValue, primaryKey, fkSchema, fkName, fkTable, origSchema, origTable, origCol, refSchema, refTable, refCol;
    std::vector<std::wstring> pk_fields, fk_fieldNames;
    std::map<unsigned long,std::vector<FKField *> > foreign_keys;
    SQLWCHAR szColumnName[256], szTypeName[256], szRemarks[256], szColumnDefault[256], szIsNullable[256], pkName[SQL_MAX_COLUMN_NAME_LEN + 2];
    SQLWCHAR szFkTable[SQL_MAX_COLUMN_NAME_LEN + 1], szPkCol[SQL_MAX_COLUMN_NAME_LEN + 2], szPkTable[SQL_MAX_COLUMN_NAME_LEN + 2], szPkSchema[SQL_MAX_COLUMN_NAME_LEN + 2], szFkTableSchema[SQL_MAX_SCHEMA_NAME_LEN + 1], szFkCol[SQL_MAX_COLUMN_NAME_LEN + 2], szFkName[256], szFkCatalog[SQL_MAX_CATALOG_NAME_LEN + 2];
    SQLSMALLINT updateRule = 0, deleteRule = 0, keySequence = 0;
    SQLLEN cbPkCol, cbFkTable, cbFkCol, cbFkName, cbFkSchemaName, cbUpdateRule, cbDeleteRule, cbKeySequence, cbFkCatalog, fkNameLength = 256;
    SQLLEN cbColumnName, cbDataType, cbTypeName, cbColumnSize, cbBufferLength, cbDecimalDigits, cbNumPrecRadix, pkLength;
    SQLLEN cbNullable, cbRemarks, cbColumnDefault, cbSQLDataType, cbDatetimeSubtypeCode, cbCharOctetLength, cbOrdinalPosition, cbIsNullable;
    SQLSMALLINT DataType, DecimalDigits = 0, NumPrecRadix, Nullable = 0, SQLDataType, DatetimeSubtypeCode, numCols = 0;
    SQLINTEGER ColumnSize = 0, BufferLength, CharOctetLength, OrdinalPosition;
    if( pimpl.m_subtype == L"PostgreSQL" )
        query4 = L"SELECT trim( indexname ) FROM " + catalog + L".pg_catalog.pg_indexes WHERE tablename = ? AND schemaname = ?";
    if( pimpl.m_subtype == L"MySQL" )
    {
        query4 = L"SELECT index_name FROM information_schema.statistics WHERE table_name = ? AND table_schema = ?;";
        query = L"SELECT engine FROM information_schema.tables WHERE table_name = ? AND table_schema = ?";
    }
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query4 = L"SELECT i.name FROM " + catalog + L".sys.indexes i, " + catalog + L".sys.tables t WHERE i.object_id = t.object_id AND SCHEMA_NAME(t.schema_id) = ? AND t.name = ?;";
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query4 = L"SELECT o.name, i.name FROM sysobjects o, sysindexes i, sysusers u WHERE o.id = i.id AND o.uid = u.uid AND u.name = ? AND o.name= ?";
    if( pimpl.m_subtype == L"Sybase SQL Anywhere" )
        query4 = L"SELECT i.index_name FROM sys.sysindex i, sys.systable t, sys.sysuserperm u WHERE i.table_id = t.table_id AND t.creator = u.user_id AND t.table_name = 'customer' AND u.user_name  = 'dba';";
    if( pimpl.m_subtype == L"SQL Anywhere" )
        query4 = L"SELECT iname FROM sys.sysindexes WHERE tname = ? AND creator = ?";
    if( pimpl.m_subtype == L"Oracle" )
        query4 = L"SELECT index_name FROM all_indexes WHERE table_name = UPPER(?)";
    std::wstring schema, table;
    auto pos = schemaName.rfind( '.' );
    if( pos != std::wstring::npos )
        schema = schemaName.substr( pos + 1 );
    else
        schema = schemaName;
    pos = tableName.rfind( '.' );
    if( pos != std::wstring::npos )
        table = tableName.substr( pos + 1 );
    else
        table = tableName;
    memset( table_name.get(), '\0', table.length() + 2 );
    memset( schema_name.get(), '\0', schema.length() + 2 );
    memset( catalog_name.get(), '\0', catalog.length() + 2 );
    uc_to_str_cpy( table_name.get(), table );
    uc_to_str_cpy( schema_name.get(), schemaName );
    uc_to_str_cpy( catalog_name.get(), catalog );
    if( tableAdded )
    {
        if( GetTableOwner( catalog, schemaName, tableName, owner, errors ) )
        {
            result = 1;
            ret = SQL_ERROR;
        }
        else
        {
            SQLSMALLINT lenUsed;
            SQLSMALLINT bufferSize = 1024;
            if( schemaName != L"\"sys\"" )
            {
                ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    result = 1;
                }
                if( !result )
                {
                    std::wstring name;
                    std::wstring query2 = L"SELECT * FROM ";
                    if( pimpl.m_subtype != L"MySQL" )
                    {
                        if( catalog.rfind( '.' ) == std::wstring::npos )
                            name = catalog;
                        else
                            name = L"\"" + catalog + L"'";
                        query2 += name + L".";
                    }
                    if( schemaName.rfind( '.' ) == std::wstring::npos )
                        name = schemaName;
                    else
                        name = L"\"" + schemaName + L"'";
                    if( catalog != schemaName )
                        query2 += name + L".";
                    pos = tableName.rfind( '.' );
                    if( pos != std::wstring::npos )
                        name = tableName.substr( pos + 1 );
                    else
                        name = tableName;
                    query2 += name;
                    std::unique_ptr<SQLWCHAR[]> szTableName( new SQLWCHAR[query2.size() + 2] );
                    memset( szTableName.get(), '\0', query2.size() + 2 );
                    uc_to_str_cpy( szTableName.get(), query2 );
                    ret = SQLExecDirect( m_hstmt, szTableName.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLNumResultCols( m_hstmt, &numCols );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        result = 1;
                    }
                }
                if( !result )
                {
                    std::unique_ptr<SQLWCHAR[]> columnNames( new SQLWCHAR[sizeof( SQLWCHAR ) * SQL_MAX_COLUMN_NAME_LEN + 2] );
                    memset( columnNames.get(), '\0', sizeof( SQLWCHAR ) * SQL_MAX_COLUMN_NAME_LEN + 2 );
                    SQLLEN autoincrement;
                    for( unsigned short i = 0; i < numCols; i++ )
                    {
                        autoincrement = SQL_FALSE;
                        ret = SQLColAttribute( m_hstmt, i + 1, SQL_DESC_LABEL, columnNames.get(), bufferSize, &lenUsed, NULL );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            result = 1;
                            autoinc_fields.clear();
                            break;
                        }
                        if( !result )
                        {
                            ret = SQLColAttribute( m_hstmt, (SQLUSMALLINT) i + 1, SQL_DESC_AUTO_UNIQUE_VALUE, NULL, 0, NULL, &autoincrement );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errors, STMT_ERROR );
                                result = 1;
                                autoinc_fields.clear();
                                break;
                            }
                            if( !result )
                            {
                                if( autoincrement == SQL_TRUE )
                                {
                                    std::wstring colName;
                                    str_to_uc_cpy( colName, columnNames.get() );
                                    autoinc_fields.push_back( colName );
                                }
                            }
                        }
                    }
                    if( !result )
                    {
                        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
                    }
                    else
                    {
                        result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                    }
                    if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, CONN_ERROR );
                        result = 1;
                    }
                    if( !result )
                    {
                        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            result = 1;
                            autoinc_fields.clear();
                        }
                        m_hstmt = 0;
                    }
                }
            }
            if( !result )
            {
                ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, CONN_ERROR );
                    autoinc_fields.clear();
                    result = 1;
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, szPkSchema, SQL_MAX_COLUMN_NAME_LEN + 2, &cbPkCol );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        result = 1;
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, szPkTable, SQL_MAX_COLUMN_NAME_LEN + 2, &cbPkCol );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, szPkCol, SQL_MAX_COLUMN_NAME_LEN + 2, &cbPkCol );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 5, SQL_C_WCHAR, szFkCatalog, SQL_MAX_CATALOG_NAME_LEN + 2, &cbFkCatalog );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 6, SQL_C_WCHAR, szFkTableSchema, SQL_MAX_TABLE_NAME_LEN + 1, &cbFkSchemaName );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 7, SQL_C_WCHAR, szFkTable, SQL_MAX_TABLE_NAME_LEN + 1, &cbFkTable );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 8, SQL_C_WCHAR, szFkCol, SQL_MAX_COLUMN_NAME_LEN + 2, &cbFkCol );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 9, SQL_C_SSHORT, &keySequence, SQL_MAX_TABLE_NAME_LEN + 1, &cbKeySequence );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 10, SQL_C_SSHORT, &updateRule, SQL_MAX_COLUMN_NAME_LEN + 1, &cbUpdateRule );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 11, SQL_C_SSHORT, &deleteRule, SQL_MAX_COLUMN_NAME_LEN + 1, &cbDeleteRule );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 12, SQL_C_WCHAR, szFkName, fkNameLength, &cbFkName );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"Oracle" )
                            ret = SQLForeignKeys( m_hstmt, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
                        else
                            ret = SQLForeignKeys( m_hstmt, nullptr, 0, nullptr, 0, nullptr, 0, catalog_name.get(), SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        bool fkFound = false;
                        std::map<int, std::vector<std::wstring> >origFields, refFields;
                        memset( szFkName, '\0', fkNameLength );
                        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
                        {
                            str_to_uc_cpy( origCol, szPkCol );
                            str_to_uc_cpy( refCol, szFkCol );
                            origFields[keySequence].push_back( origCol );
                            refFields[keySequence].push_back( refCol );
                            fkFound = true;
                            origCol = L"";
                            refCol = L"";
                            FK_ONUPDATE update_constraint = NO_ACTION_UPDATE;
                            FK_ONDELETE delete_constraint = NO_ACTION_DELETE;
                            if( szFkName[0] == '\0' )
                                fkName = L"";
                            else
                                str_to_uc_cpy( fkName, szFkName );
                            str_to_uc_cpy( origSchema, schema_name.get() );
                            str_to_uc_cpy( origTable, table_name.get() );
                            str_to_uc_cpy( origCol, szPkCol );
                            str_to_uc_cpy( refSchema, szPkSchema );
                            str_to_uc_cpy( refTable, szPkTable );
                            str_to_uc_cpy( refCol, szFkCol );
                            switch( updateRule )
                            {
                            case SQL_NO_ACTION:
                            case SQL_RESTRICT:
                                update_constraint = NO_ACTION_UPDATE;
                                break;
                            case SQL_SET_NULL:
                                update_constraint = SET_NULL_UPDATE;
                                break;
                            case SQL_SET_DEFAULT:
                                update_constraint = SET_DEFAULT_UPDATE;
                                break;
                            case SQL_CASCADE:
                                update_constraint = CASCADE_UPDATE;
                                break;
                            }
                            if( pimpl.m_subtype == L"Microsoft SQL Server" && updateRule == SQL_RESTRICT )
                                update_constraint = NO_ACTION_UPDATE;
                            switch( deleteRule )
                            {
                            case SQL_NO_ACTION:
                            case SQL_RESTRICT:
                                delete_constraint = NO_ACTION_DELETE;
                                break;
                            case SQL_SET_NULL:
                                delete_constraint = SET_NULL_DELETE;
                                break;
                            case SQL_SET_DEFAULT:
                                delete_constraint = SET_DEFAULT_DELETE;
                                break;
                            case SQL_CASCADE:
                                delete_constraint = CASCADE_DELETE;
                                break;
                            }
                            if( pimpl.m_subtype == L"Microsoft SQL Server" && deleteRule == SQL_RESTRICT )
                                delete_constraint = NO_ACTION_DELETE;
                            //id,         name,   orig_schema,  table_name,  orig_field,  ref_schema, ref_table, ref_field, update_constraint, delete_constraint
                            foreign_keys[keySequence].push_back( new FKField( keySequence, fkName, origSchema, origTable, origCol, refSchema,  refTable,  refCol, origFields[keySequence], refFields[keySequence], update_constraint, delete_constraint ) );
                            fk_fieldNames.push_back( origCol );
                            primaryKey = L"";
                            fkSchema = L"";
                            fkTable = L"";
                            fkName = L"";
                            memset( szFkName, '\0', fkNameLength );
                            memset( szFkTable, '\0', SQL_MAX_TABLE_NAME_LEN + 1 );
                            memset( szPkTable, '\0', SQL_MAX_TABLE_NAME_LEN + 1 );
                            origSchema = L"";
                            origTable = L"";
                            origCol = L"";
                            refSchema = L"";
                            refTable = L"";
                            refCol = L"";
                        }
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            origFields.clear();
                            refFields.clear();
                            result = 1;
                        }
                        if( result == 1 )
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                        }
                        else
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
                        }
                        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, CONN_ERROR );
                            result = 1;
                        }
                        if( !result )
                        {
                            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errors, CONN_ERROR );
                                autoinc_fields.clear();
                                result = 1;
                            }
                            else
                                m_hstmt = 0;
                        }
                    }
                }
            }
            if( !result )
            {
                ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, CONN_ERROR );
                    autoinc_fields.clear();
                    result = 1;
                }
                else
                {
                    ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, pkName, SQL_MAX_COLUMN_NAME_LEN + 2, &pkLength );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        result = 1;
                    }
                    if( !result )
                    {
                        if( pimpl.m_subtype == L"MySQL" || pimpl.m_subtype == L"OPracle" )
                            ret = SQLPrimaryKeys( m_hstmt, NULL, SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
                        else
                            ret = SQLPrimaryKeys( m_hstmt, catalog_name.get(), SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            result = 1;
                        }
                        if( !result )
                        {
                            for( ret = SQLFetch( m_hstmt ); ( ret != SQL_SUCCESS || ret != SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
                            {
                                std::wstring pkFieldName;
                                str_to_uc_cpy( pkFieldName, pkName );
                                pk_fields.push_back( pkFieldName );
                            }
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                            {
                                GetErrorMessage( errors, STMT_ERROR );
                                autoinc_fields.clear();
                                pk_fields.clear();
                                result = 1;
                            }
                        }
                        if( result == 1 )
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                        }
                        else
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
                        }
                        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, CONN_ERROR );
                            result = 1;
                        }
                        if( !result )
                        {
                            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                            {
                                GetErrorMessage( errors, STMT_ERROR );
                                autoinc_fields.clear();
                                pk_fields.clear();
                                result = 1;
                            }
                            else
                            {
                                m_hstmt = 0;
                            }
                        }
                    }
                }
            }
            SQLSMALLINT numColumns;
            if( !result )
            {
                ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, CONN_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    result = 1;
                }
                if( !result )
                {
                    if( pimpl.m_subtype == L"Oracle" || pimpl.m_subtype == L"MySQL" )
                        ret = SQLColumns( m_hstmt, nullptr, SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS, NULL, 0 );
                    else
                        ret = SQLColumns( m_hstmt, catalog_name.get(), SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS, NULL, 0);
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLNumResultCols( m_hstmt, &numColumns );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, szColumnName, 256, &cbColumnName );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 5, SQL_C_SSHORT, &DataType, 0, &cbDataType );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 6, SQL_C_WCHAR, szTypeName, 256, &cbTypeName );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 7, SQL_C_SLONG, &ColumnSize, 0, &cbColumnSize );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 8, SQL_C_SLONG, &BufferLength, 0, &cbBufferLength );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 9, SQL_C_SSHORT, &DecimalDigits, 0, &cbDecimalDigits );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 10, SQL_C_SSHORT, &NumPrecRadix, 0, &cbNumPrecRadix );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 11, SQL_C_SSHORT, &Nullable, 0, &cbNullable );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindCol( m_hstmt, 12, SQL_C_WCHAR, szRemarks, 256, &cbRemarks );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        result = 1;
                    }
                }
                if( !result && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 13, SQL_C_WCHAR, szColumnDefault, 256, &cbColumnDefault );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result  && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 14, SQL_C_SSHORT, &SQLDataType, 0, &cbSQLDataType );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result  && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 15, SQL_C_SSHORT, &DatetimeSubtypeCode, 0, &cbDatetimeSubtypeCode );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result  && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 16, SQL_C_SLONG, &CharOctetLength, 0, &cbCharOctetLength );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result  && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 17, SQL_C_SLONG, &OrdinalPosition, 0, &cbOrdinalPosition );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result  && ( pimpl.m_subtype != L"Sybase SQL Anywhere" || ( pimpl.m_subtype == L"Sybase SQL Anywhere" && pimpl.m_versionMajor > 6 ) ) )
                {
                    ret = SQLBindCol( m_hstmt, 18, SQL_C_WCHAR, szIsNullable, 256, &cbIsNullable );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    int i = 0;
                    for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
                    {
                        str_to_uc_cpy( fieldName, szColumnName );
                        str_to_uc_cpy( fieldType, szTypeName );
                        str_to_uc_cpy( defaultValue, szColumnDefault );
                        std::wstring tempTableName;
                        str_to_uc_cpy( tempTableName, table_name.get() );
                        TableField *field = new TableField( fieldName, fieldType, ColumnSize, DecimalDigits, catalog + L"." + schemaName + L"." + tempTableName + L"." + fieldName, defaultValue, Nullable == 1, std::find( autoinc_fields.begin(), autoinc_fields.end(), fieldName ) != autoinc_fields.end() ? true : false, std::find( pk_fields.begin(), pk_fields.end(), fieldName ) != pk_fields.end(), std::find( fk_fieldNames.begin(), fk_fieldNames.end(), fieldName ) != fk_fieldNames.end() );
                        field->SetOwnerTable( schemaName, odbc_pimpl->m_currentTableOwner, tableName );
                        if( GetFieldProperties( tableName, schemaName, odbc_pimpl->m_currentTableOwner, fieldName, field, errors ) )
                        {
                            GetErrorMessage( errors, 2 );
                            result = 1;
                            break;
                        }
                        fields.push_back( field );
                        fieldName = L"";
                        fieldType = L"";
                        defaultValue = L"";
                        i++;
                    }
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        fields.clear();
                        result = 1;
                    }
                }
            }
            if( result == 1 )
            {
                result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            else
            {
                result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            }
            if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errors, CONN_ERROR );
                result = 1;
            }
            if( !result )
            {
                ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
                else
                {
                    m_hstmt = 0;
                }
            }
            if( !result )
            {
                ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, CONN_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query4.length() + 2] );
            SQLULEN ParamSize;
            SQLLEN cbSchemaName = SQL_NTS, cbTableName = SQL_NTS;
            SQLWCHAR name[SQL_MAX_COLUMN_NAME_LEN];
            if( !result )
            {
                memset( qry.get(), '\0', query4.length() + 2 );
                uc_to_str_cpy( qry.get(), query4 );
                ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLDescribeParam( m_hstmt, 1, &DataType, &ParamSize, &DecimalDigits, &Nullable);
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, DataType, ParamSize, DecimalDigits, table_name.get(), 0, &cbSchemaName );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            if( pimpl.m_subtype != L"Oracle" )
            {
                if( !result )
                {
                     ret = SQLDescribeParam( m_hstmt, 2, &DataType, &ParamSize, &DecimalDigits, &Nullable);
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        fields.clear();
                        result = 1;
                    }
                }
                if( !result )
                {
                    ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, DataType, ParamSize, DecimalDigits, schema_name.get(), 0, &cbTableName );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errors, STMT_ERROR );
                        autoinc_fields.clear();
                        pk_fields.clear();
                        fields.clear();
                        result = 1;
                    }
                }
            }
            if( !result )
            {
                ret = SQLExecute( m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            if( !result )
            {
                SQLLEN cbIndexName;
                ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &name, SQL_MAX_COLUMN_NAME_LEN, &cbIndexName );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
            }
            if( !result )
            {
                for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
                {
                    std::wstring temp;
                    str_to_uc_cpy( temp, name );
                    indexes.push_back( temp );
                }
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errors, STMT_ERROR );
                autoinc_fields.clear();
                pk_fields.clear();
                fields.clear();
                indexes.clear();
                result = 1;
            }
            if( m_hstmt )
            {
                ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, STMT_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    indexes.clear();
                    result = 1;
                }
                else
                {
                    m_hstmt = 0;
                }
            }
            if( result == 1 )
            {
                result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            }
            else
            {
                result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            }
            if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errors, CONN_ERROR );
                result = 1;
            }
            SQLWCHAR engine[50];
            if( !result && pimpl.m_subtype == L"MySQL" )
            {
                ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errors, CONN_ERROR );
                    autoinc_fields.clear();
                    pk_fields.clear();
                    fields.clear();
                    result = 1;
                }
                if( !result )
                {
                    qry.reset( new SQLWCHAR[query.length() + 2] );
                    memset( qry.get(), '\0', query.length() + 2 );
                    uc_to_str_cpy( qry.get(), query );
                    if( !result )
                    {
                        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableName.length(), 0, table_name.get(), 0, &cbTableName );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schema.length(), 0, schema_name.get(), 0, &cbTableName );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLExecute( m_hstmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    SQLLEN ind;
                    if( !result )
                    {
                        ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &engine, 50, &ind );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLFetch( m_hstmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                    }
                    if( !result )
                    {
                        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
                        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, STMT_ERROR );
                            autoinc_fields.clear();
                            pk_fields.clear();
                            fields.clear();
                            indexes.clear();
                            result = 1;
                        }
                        else
                        {
                            m_hstmt = 0;
                        }
                        if( result == 1 )
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
                        }
                        else
                        {
                            result = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
                        }
                        if( result != SQL_SUCCESS && result != SQL_SUCCESS_WITH_INFO )
                        {
                            GetErrorMessage( errors, CONN_ERROR );
                            result = 1;
                        }
                    }
                }
            }
            if( !result )
            {
                std::wstring tempSchemaName, tempTableName;
                str_to_uc_cpy( tempSchemaName, schema_name.get() );
                str_to_uc_cpy( tempTableName, table_name.get() );
                if( pimpl.m_subtype == L"Microsoft SQL Server" && tempSchemaName == L"sys" )
                    tempTableName = tempSchemaName + L"." + tempTableName;
                std::vector<std::wstring> pk;
                for( std::vector<TableField *>::iterator it = fields.begin (); it < fields.end (); ++it )
                {
                    if( (*it)->IsPrimaryKey() )
                        pk.push_back( (*it)->GetFieldName() );
                }
                std::wstring tableEngine;
                str_to_uc_cpy( tableEngine, engine );
                DatabaseTable *new_table = new DatabaseTable( tempTableName, tempSchemaName, fields, pk, foreign_keys );
                new_table->SetFullName( catalog + L"." + tempSchemaName + L"." + tempTableName );
                new_table->SetTableOwner( owner );
                new_table->SetCatalog( catalog );
                new_table->SetNumberOfFields( fields.size() );
                new_table->SetTableEngine( tableEngine );
                long tabled = 0;
                if( GetTableId( new_table->GetCatalog(), new_table->GetSchemaName(), new_table->GetTableName(), tabled, errors ) )
                {
                    result = 1;
                }
                else
                {
                    new_table->SetTableId( tabled );
                    if( GetTableProperties( new_table, errors ) )
                    {
                        result = 1;
                    }
                    else
                    {
                        new_table->SetIndexNames( indexes );
                        pimpl.m_tables[catalog].push_back( new_table );
                        fields.erase( fields.begin(), fields.end() );
                        foreign_keys.erase( foreign_keys.begin(), foreign_keys.end() );
                        fields.clear();
                        foreign_keys.clear();
                        pk_fields.clear();
                        fk_fieldNames.clear();
                        indexes.clear();
                    }
                }
            }
        }
    }
    else
    {
        pimpl.m_tableNames.erase( std::remove( pimpl.m_tableNames.begin(), pimpl.m_tableNames.end(), tableName ), pimpl.m_tableNames.end() );
        for( std::map<std::wstring, std::vector<DatabaseTable *> >::iterator it = pimpl.m_tables.begin(); it != pimpl.m_tables.end(); it++ )
        {
            std::vector<DatabaseTable *> tableVec = (*it).second;
            for( std::vector<DatabaseTable *>::iterator it1 = tableVec.begin(); it1 < tableVec.end(); it1++ )
            {
                if( (*it1)->GetTableName() == tableName )
                {
                    delete (*it1);
                    (*it1) = nullptr;
                }
            }
            (*it).second.clear();
        }
    }
    return result;
}

void ODBCDatabase::GetConnectedUser(const std::wstring &dsn, std::wstring &connectedUser)
{
    std::unique_ptr<SQLWCHAR[]> connectDSN( new SQLWCHAR[dsn.length() + 2] );
    memset( connectDSN.get(), '\0', dsn.length() + 2 );
    uc_to_str_cpy( connectDSN.get(), dsn );
    SQLWCHAR entry[50];
    SQLWCHAR fileName[16];
    SQLWCHAR retBuffer[256];
    SQLWCHAR defValue[50];
    memset( entry, '\0', 50 );
    memset( defValue, '\0', 50 );
    memset( fileName, '\0', 16 );
    uc_to_str_cpy( retBuffer, L"" );
    uc_to_str_cpy( entry, L"UID" );
    uc_to_str_cpy( fileName, L"odbc.ini" );
    int ret = SQLGetPrivateProfileString( connectDSN.get(), entry, defValue, retBuffer, 256, fileName );
    if( ret < 0 )
        connectedUser = L"";
    else if( ret == 0 )
    {
        memset( entry, '\0', 50 );
        uc_to_str_cpy( entry, L"UserId" );
        ret = SQLGetPrivateProfileString( connectDSN.get(), entry, defValue, retBuffer, 256, fileName );
        if( ret < 0 )
            connectedUser = L"";
        else if( ret == 0 )
        {
            memset( entry, '\0', 50 );
            uc_to_str_cpy( entry, L"UID" );
            ret = SQLGetPrivateProfileString( connectDSN.get(), entry, defValue, retBuffer, 256, fileName );
            if( ret < 0 )
                connectedUser = L"";
            else
                str_to_uc_cpy( connectedUser, retBuffer );
        }
        else
            str_to_uc_cpy( connectedUser, retBuffer );
    }
    else
        str_to_uc_cpy( connectedUser, retBuffer );
}

void ODBCDatabase::GetConnectionPassword(const std::wstring &dsn, std::wstring &connectionPassword, std::vector<std::wstring> &errorMsg)
{
    std::unique_ptr<SQLWCHAR[]> connectDSN( new SQLWCHAR[dsn.length() + 2] );
    memset( connectDSN.get(), '\0', dsn.length() + 2 );
    uc_to_str_cpy( connectDSN.get(), dsn );
    SQLWCHAR fileName[16];
    SQLWCHAR entry[50];
    SQLWCHAR retBuffer[256];
    SQLWCHAR defValue[50];
    memset( fileName, '\0', 16 );
    memset( defValue, '\0', 50 );
    memset( entry, '\0', 50 );
    uc_to_str_cpy( fileName, L"odbc.ini" );
    uc_to_str_cpy( retBuffer, L"" );
    uc_to_str_cpy( entry, L"Password" );
    int ret = SQLGetPrivateProfileString( connectDSN.get(), entry, defValue, retBuffer, 256, fileName );
    if( ret < 0 )
    {
        GetDSNErrorMessage( errorMsg );
        connectionPassword = L"";
    }
    else if( ret == 0 )
    {
        memset( entry, '\0', 50 );
        uc_to_str_cpy( entry, L"PWD" );
        ret = SQLGetPrivateProfileString( connectDSN.get(), entry, defValue, retBuffer, 256, fileName );
        if( ret > 0 )
            str_to_uc_cpy( connectionPassword, retBuffer );
    }
    else
        str_to_uc_cpy( connectionPassword, retBuffer );
}

bool ODBCDatabase::IsFieldPropertiesExist(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, std::vector<std::wstring> &errorMsg)
{
    bool exist = false;
    int result = 0;
    SQLLEN cbTableName = SQL_NTS, cbOwnerName = SQL_NTS, cbFieldName = SQL_NTS;
    std::wstring query = L"SELECT 1 FROM abcatcol WHERE abc_tnam = ? AND abc_ownr = ? AND abc_cnam = ?;";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    SQLWCHAR *table_name = new SQLWCHAR[tableName.length() + schemaName.length() + 4];
    std::unique_ptr<SQLWCHAR[]> owner_name( new SQLWCHAR[ownerName.length() + 2] ), field_name( new SQLWCHAR[fieldName.length() + 2] );
    memset( table_name, '\0', tableName.length() + schemaName.length() + 4 );
    memset( owner_name.get(), '\0', ownerName.length() + 2 );
    memset( field_name.get(), '\0', fieldName.length() + 2 );
    uc_to_str_cpy( table_name, schemaName );
    if( pimpl.m_subtype == L"MySQL" )
        uc_to_str_cpy( table_name, L"/" );
    else
        uc_to_str_cpy( table_name, L"." );
    uc_to_str_cpy( table_name, tableName );
    uc_to_str_cpy( owner_name.get(), ownerName );
    uc_to_str_cpy( field_name.get(), fieldName );
    SQLRETURN ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        return exist;
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        result = 1;
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, tableName.length(), 0, table_name, 0, &cbTableName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            result = 1;
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, ownerName.length(), 0, owner_name.get(), 0, &cbOwnerName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            result = 1;
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, fieldName.length(), 0, field_name.get(), 0, &cbFieldName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            result = 1;
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
         if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
             result = 1;
    }
    if( !result )
    {
        ret = SQLFetch( m_hstmt );
        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
            exist = true;
    }
    if( result  )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        result = 1;
    }
    ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    m_hstmt = 0;
    delete[] table_name;
    table_name = nullptr;
    return exist;
}

/*int ODBCDatabase::EditTableData(const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query = L"SELECT * FROM " + schemaName + L"." + tableName + L";";
    SQLWCHAR *qry = new SQLWCHAR[query.length() + 2];
    memset( qry, '\0', query.length() + 2 );
    uc_to_str_cpy( qry, query );
    SQLRETURN ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
    {
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                SQLSMALLINT count;
                ret = SQLNumResultCols( m_hstmt, &count );
            }
        }
    }
    delete[] qry;
    qry = nullptr;
    return result;
}
*/
int ODBCDatabase::PrepareStatement(const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query = L"SELECT * FROM " + schemaName + L"." + tableName + L";";
    SQLWCHAR *qry = new SQLWCHAR[query.length() + 2];
    memset( qry, '\0', query.length() + 2 );
    uc_to_str_cpy( qry, query );
    SQLRETURN ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    else
    {
        ret = SQLPrepare( m_hstmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        else
        {
            ret = SQLExecute( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    return result;
}

int ODBCDatabase::EditTableData(std::vector<DataEditFiield> &row, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLSMALLINT columnCount, *nameLen = nullptr, *dataType = nullptr, *decimal = nullptr, *nullable = nullptr;
    SQLULEN  *columnSize = nullptr;
    SQLRETURN ret;
    SQLWCHAR *fieldString = nullptr;
    SQLWCHAR *fieldStr = nullptr;
    char *fieldBlob = nullptr;
    SQLINTEGER fieldInt;
    SQLFLOAT fieldFloat;
    SQLLEN *columnDataLen = nullptr;
    std::wstring strCol;
    std::wstring stringCol;
    if( m_fieldsInRecordSet == 0 )
    {
        ret = SQLNumResultCols( m_hstmt, &columnCount );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        else
            m_fieldsInRecordSet = columnCount;
    }
    if( !result )
    {
        ret = SQLFetch( m_hstmt );
        if( ret == SQL_NO_DATA )
        {
            result = NO_MORE_ROWS;
        }
        else if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( !result )
        {
            nameLen = new SQLSMALLINT[m_fieldsInRecordSet];
            dataType = new SQLSMALLINT[m_fieldsInRecordSet];
            columnSize = new SQLULEN[m_fieldsInRecordSet];
            decimal = new SQLSMALLINT[m_fieldsInRecordSet];
            nullable = new SQLSMALLINT[m_fieldsInRecordSet];
            columnDataLen = new SQLLEN[m_fieldsInRecordSet];
            for( unsigned short i = 0; i < m_fieldsInRecordSet; i++ )
            {
                SQLSMALLINT ctype;
                int valueType;
                ret = SQLDescribeCol( m_hstmt, i + 1, NULL, 0, &nameLen[i], &dataType[i], &columnSize[i], &decimal[i], &nullable[i] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                    break;
                }
                else
                {
                    switch( dataType[i] )
                    {
                    case SQL_CHAR:
                    case SQL_VARCHAR:
                    case SQL_LONGVARCHAR:
                        ctype = SQL_C_CHAR;
                        valueType = 3;
                        fieldString = new SQLWCHAR[columnSize[i] + 2];
                        memset( fieldString, '\0', columnSize[i] + 2 );
                        ret = SQLGetData( m_hstmt, i + 1, ctype, fieldString, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            str_to_uc_cpy( stringCol, fieldString );
                            row.push_back( DataEditFiield( stringCol ) );
                            delete[] fieldString;
                            fieldString = nullptr;
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_WCHAR:
                    case SQL_WVARCHAR:
                    case SQL_WLONGVARCHAR:
                        ctype = SQL_C_WCHAR;
                        valueType = 3;
                        fieldStr = new SQLWCHAR[columnSize[i] + 2];
                        memset( fieldStr, '\0', columnSize[i] + 2 );
                        ret = SQLGetData( m_hstmt, i + 1, ctype, fieldString, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            str_to_uc_cpy( strCol, fieldStr );
                            row.push_back( DataEditFiield( strCol ) );
                            delete fieldString;
                            fieldString = nullptr;
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_DECIMAL:
                    case SQL_NUMERIC:
                    case SQL_SMALLINT:
                        if( dataType[i] == SQL_NUMERIC )
                            ctype = SQL_C_NUMERIC;
                        else
                            ctype = SQL_C_SSHORT;
                        valueType = 1;
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldInt, 0, &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( std::to_wstring( fieldInt ) ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_INTEGER:
                        ctype = SQL_C_SLONG;
                        valueType = 1;
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldInt, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( std::to_wstring( fieldInt ) ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_REAL:
                        ctype = SQL_C_FLOAT;
                        valueType = 2;
                        ret = SQLBindCol( m_hstmt, i + 1, ctype, &fieldFloat, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( fieldFloat, columnSize[i], decimal[i] ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_FLOAT:
                    case SQL_DOUBLE:
                        ctype = SQL_C_DOUBLE;
                        valueType = 2;
                        ret = SQLBindCol( m_hstmt, i + 1, ctype, &fieldFloat, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( fieldFloat, columnSize[i], decimal[i] ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_BIT:
                        ctype = SQL_C_BIT;
                        valueType = 3;
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldInt, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( std::to_wstring( fieldInt ) ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_TINYINT:
                        ctype = SQL_C_STINYINT;
                        valueType = 1;
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldInt, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( std::to_wstring( fieldInt ) ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_BIGINT:
                        ctype = SQL_C_SBIGINT;
                        valueType = 1;
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldInt, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            row.push_back( DataEditFiield( std::to_wstring( fieldInt ) ) );
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_BINARY:
                    case SQL_VARBINARY:
                    case SQL_LONGVARBINARY:
                        ctype = SQL_C_BINARY;
                        valueType = 3;
                        fieldBlob = new char[columnSize[i]];
                        ret = SQLGetData( m_hstmt, i + 1, ctype, &fieldBlob, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    case SQL_TYPE_DATE:
                    case SQL_TYPE_TIME:
                    case SQL_TYPE_TIMESTAMP:
                    case SQL_INTERVAL_MONTH:
                    case SQL_INTERVAL_YEAR:
                    case SQL_INTERVAL_YEAR_TO_MONTH:
                    case SQL_INTERVAL_DAY:
                    case SQL_INTERVAL_HOUR:
                    case SQL_INTERVAL_MINUTE:
                    case SQL_INTERVAL_SECOND:
                    case SQL_INTERVAL_DAY_TO_HOUR:
                    case SQL_INTERVAL_DAY_TO_MINUTE:
                    case SQL_INTERVAL_DAY_TO_SECOND:
                    case SQL_INTERVAL_HOUR_TO_MINUTE:
                    case SQL_INTERVAL_HOUR_TO_SECOND:
                    case SQL_INTERVAL_MINUTE_TO_SECOND:
                        ctype = SQL_C_WCHAR;
                        valueType = 3;
                        fieldStr = new SQLWCHAR[columnSize[i] + 2];
                        memset( fieldStr, '\0', columnSize[i] + 2 );
                        ret = SQLGetData( m_hstmt, i + 1, ctype, fieldString, columnSize[i], &columnDataLen[i] );
                        if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                        {
                            str_to_uc_cpy( strCol, fieldStr );
                            row.push_back( DataEditFiield( strCol ) );
                            delete fieldString;
                            fieldString = nullptr;
                        }
                        else
                        {
                            GetErrorMessage( errorMsg, STMT_ERROR );
                            result = 1;
                            break;
                        }
                        break;
                    }
                    if( result )
                    {
                        GetErrorMessage( errorMsg, 1, m_hstmt );
                       result = 1;
                       break;
                    }
                }
            }
        }
    }
    delete[] nameLen;
    nameLen = nullptr;
    delete[] dataType;
    dataType = nullptr;
    delete[] columnSize;
    columnSize = nullptr;
    delete[] decimal;
    decimal = nullptr;
    delete[] nullable;
    nullable = nullptr;
    delete[] columnDataLen;
    columnDataLen = nullptr;
    return result;
}

int ODBCDatabase::FinalizeStatement(std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLRETURN ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    m_fieldsInRecordSet = 0;
    return result;
}

int ODBCDatabase::GetTableCreationSyntax(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &syntax, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query;
    SQLLEN cbParam[2] = {SQL_NTS, SQL_NTS};
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query = createtable;
    if( pimpl.m_subtype == L"MySQL" )
        query = L"SHOW CREATE TABLE " + schema + L"." + table;
    if( pimpl.m_subtype == L"Oracle" )
        query = L"SELECT DBMS_METADATA.GET_DDL('TABLE', ?, ?) FROM DUAL;";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    std::unique_ptr<SQLWCHAR[]> cat( new SQLWCHAR[catalog.length() + 2] );
    memset( cat.get(), '\0', catalog.length() + 2 );
    uc_to_str_cpy( cat.get(), catalog );
    std::unique_ptr<SQLWCHAR[]> schemaName( new SQLWCHAR[schema.length() + 2] );
    memset( schemaName.get(), '\0', schema.length() + 2 );
    uc_to_str_cpy( schemaName.get(), schema );
    std::unique_ptr<SQLWCHAR[]> tableName( new SQLWCHAR[table.length() + 2] );
    memset( tableName.get(), '\0', table.length() + 2 );
    uc_to_str_cpy( tableName.get(), table );
    auto ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        if( pimpl.m_subtype == L"Oracle" )
        {
            ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, schema.length() + 2, 0, tableName.get(), 0, &cbParam[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            if( !result )
            {
                ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, table.length() + 2, 0, schemaName.get(), 0, &cbParam[1] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    SQLSMALLINT nameLen, dataType, decimal, nullable;
    SQLULEN colSize = 0;
    if( !result )
    {
        if( pimpl.m_subtype == L"MySQL" )
        {
            ret = SQLDescribeCol( m_hstmt, 2, nullptr, 0, &nameLen, &dataType, &colSize, &decimal, &nullable );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    std::unique_ptr<SQLWCHAR[]> value( new SQLWCHAR[colSize + 2] );
    memset( value.get(), '\0', colSize + 2 );
    if( !result )
    {
        if( pimpl.m_subtype == L"MySQL" )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, value.get(), colSize + 2, &cbParam[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    if( !result )
    {
        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
        {
            if( pimpl.m_subtype == L"MySQL" )
            {
                std::wstring command;
                str_to_uc_cpy( command, value.get() );
                memset( value.get(), '\0', colSize + 2 );
                syntax.push_back( command );
            }
        }
    }
    if( result )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    m_hstmt = 0;
    return result;
}

int ODBCDatabase::AttachDatabase(const std::wstring &catalog, const std::wstring &, std::vector<std::wstring> &errorMsg)
{
    int result = 0, bufferSize = 1024;
    SQLHDBC hdbc;
    SQLSMALLINT OutConnStrLen;
    SQLWCHAR *catalogName = nullptr, *schemaName = nullptr, *tableName = nullptr;
    std::wstring cat, schema, table;
    SQLTablesDataBinding *catalogSQL = (SQLTablesDataBinding *) malloc( 5 * sizeof( SQLTablesDataBinding ) );
    RETCODE ret = SQLAllocHandle( SQL_HANDLE_DBC, m_env, &hdbc );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, ENV_ERROR );
        result = 1;
    }
    else
    {
        ret = SQLDriverConnect( hdbc, NULL, m_connectString, SQL_NTS, NULL, 0, &OutConnStrLen, SQL_DRIVER_NOPROMPT );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, 2, hdbc );
            result = 1;
        }
        else
        {
            ret = SQLAllocHandle( SQL_HANDLE_STMT, hdbc, &m_hstmt );
            if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
            {
                auto catalogDB = new SQLWCHAR[pimpl.m_dbName.length() + 2];
                memset( catalogDB, '\0', pimpl.m_dbName.length() + 2 );
                uc_to_str_cpy( catalogDB, catalog );
                for( int i = 0; i < 5; i++ )
                {
                    catalogSQL[i].TargetType = SQL_C_WCHAR;
                    catalogSQL[i].BufferLength = ( bufferSize + 1 );
                    catalogSQL[i].TargetValuePtr = malloc( sizeof( unsigned char ) * catalogSQL[i].BufferLength );
                    ret = SQLBindCol( m_hstmt, (SQLUSMALLINT) i + 1, catalogSQL[i].TargetType, catalogSQL[i].TargetValuePtr, catalogSQL[i].BufferLength, &( catalogSQL[i].StrLen_or_Ind ) );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, 1 );
                        result = 1;
                        break;
                    }
                }
                if( !result )
                {
                    ret = SQLTables( m_hstmt, catalogDB, SQL_NTS, NULL, 0, NULL, 0, NULL, 0 );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, 1 );
                        result = 1;
                    }
                    else
                    {
                        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
                        {
                            if( catalogSQL[0].StrLen_or_Ind != SQL_NULL_DATA )
                                catalogName = (SQLWCHAR *) catalogSQL[0].TargetValuePtr;
                            if( catalogSQL[1].StrLen_or_Ind != SQL_NULL_DATA )
                                schemaName = (SQLWCHAR *) catalogSQL[1].TargetValuePtr;
                            if( catalogSQL[2].StrLen_or_Ind != SQL_NULL_DATA )
                                tableName = (SQLWCHAR *) catalogSQL[2].TargetValuePtr;
                            cat = L"";
                            schema = L"";
                            table = L"";
                            str_to_uc_cpy( cat, catalogName );
                            str_to_uc_cpy( schema, schemaName );
                            str_to_uc_cpy( table, tableName );
                            if( schema == L"" && cat != L"" && schemaName != NULL )
                            {
                                schema = cat;
                                copy_uc_to_uc( schemaName, catalogName );
                            }
                            pimpl.m_tableDefinitions[cat].push_back( TableDefinition( cat, schema, table ) );
                        }
                    }
                }
            }
            for( int i = 0; i < 5; i++ )
            {
                free( catalogSQL[i].TargetValuePtr );
                catalogSQL[i].TargetValuePtr = nullptr;
            }
            free( catalogSQL );
            catalogSQL = nullptr;
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 1, m_hstmt );
                result = 1;
            }
            m_hstmt = 0;
            ret = SQLDisconnect( hdbc );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 2, hdbc );
                result = 1;
            }
            ret = SQLFreeHandle( SQL_HANDLE_DBC, hdbc );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, 2, hdbc );
                result = 1;
            }
        }
    }
    return result;
}

int ODBCDatabase::GetDatabaseNameList(std::vector<std::wstring> &names, std::vector<std::wstring> &errorMsg)
{
    std::wstring query;
    SQLWCHAR *qry = nullptr;
    int result = 0;
    SQLWCHAR *dbName = nullptr;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
        query = L"SELECT name FROM sys.databases;";
    if( pimpl.m_subtype == L"PostgreSQL" )
        query = L"SELECT datname FROM pg_database;";
    if( pimpl.m_subtype == L"Sybase" || pimpl.m_subtype == L"ASE" || pimpl.m_subtype == L"Adaptive Server Enterprise" )
        query = L"SELECT name FROM sp_helpdb";
    if( pimpl.m_subtype == L"mySQL" )
        query = L"SELECT schema_name FROM information_schema.schemata;";
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    else
    {
        qry = new SQLWCHAR[query.length() + 2];
        memset( qry, '\0', query.size() + 2 );
        uc_to_str_cpy( qry, query );
        ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        else
        {
            SQLSMALLINT nameBufLength, dataTypePtr, decimalDigitsPtr, isNullable;
            SQLULEN columnSizePtr;
            SQLLEN cDatabaseName;
            ret = SQLDescribeCol( m_hstmt, 1, NULL, 0, &nameBufLength, &dataTypePtr, &columnSizePtr, &decimalDigitsPtr, &isNullable );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            dbName = new SQLWCHAR[columnSizePtr + 1];
            if( !result )
            {
                ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, dbName, columnSizePtr, &cDatabaseName );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                }
            }
            if( !result )
            {
                ret = SQLExecute( m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
                {
                    std::wstring databaseName;
                    str_to_uc_cpy( databaseName, dbName );
                    names.push_back( databaseName );
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    delete[] qry;
    qry = nullptr;
    return result;
}

int ODBCDatabase::GetQueryRow(const std::wstring &query, std::vector<std::wstring> &values)
{
    auto result = 0;
    return result;
}

int ODBCDatabase::AddUpdateFormat(bool isAdd, const ColumnFormatDefinitions &format, std::vector<std::wstring> &errorMsg)
{
    std::wstring query;
    int result = 0;
    SQLLEN cbName = SQL_NTS, cbFormat = SQL_NTS, cbType = 0, cbCheck = 0, cbCond = SQL_NTS;
    SQLSMALLINT type = format.m_type, checksum = format.checksum;
    if( isAdd )
        query = L"INSERT INTO abcatfmt VALUES(?, ?, ?, ?)";
    else
        query = L"UPDATE abcatfmt SET abf_name = ?, abf_frmt = ?, abf_type = ?, abf_cntr = ? WHERE abf_name = ?";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    std::unique_ptr<SQLWCHAR[]> name( new SQLWCHAR[format.m_name.length() + 2] );
    memset( name.get(), '\0', format.m_name.length() + 2 );
    uc_to_str_cpy( name.get(), format.m_name );
    std::unique_ptr<SQLWCHAR[]> mask( new SQLWCHAR[format.m_format.length() + 2] );
    memset( mask.get(), '\0', format.m_format.length() + 2 );
    uc_to_str_cpy( mask.get(), format.m_format );
    std::unique_ptr<SQLWCHAR[]> oldName( new SQLWCHAR[format.m_oldName.length() + 2]);
    memset( oldName.get(), '\0', format.m_oldName.length() + 2 );
    uc_to_str_cpy( oldName.get(), format.m_oldName );
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, format.m_name.length(), 0, name.get(), 0, &cbName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, format.m_format.length(), 0, mask.get(), 0, &cbFormat );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_SSHORT, SQL_INTEGER, 0, 0, &type, 0, &cbType );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 4, SQL_PARAM_INPUT, SQL_C_SSHORT, SQL_INTEGER, 0, 0, &checksum, 0, &cbCheck );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result && !isAdd )
    {
        ret = SQLBindParameter( m_hstmt, 5, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, format.m_oldName.length(), 0, oldName.get(), 0, &cbCond );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, STMT_ERROR );
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::CreateUpdateValidationRule(bool isNew, const std::wstring &name, const std::wstring &rule, const int type, const std::wstring &message, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring errorMessage;
    std::wstring query = L"";
    SQLLEN val1 = SQL_NTS, val2 = SQL_NTS, val3 = 0, val4 = SQL_NTS, val5 = SQL_NTS;
    if( isNew )
        query = L"INSERT INTO abcatvld( abv_name, abv_vald, abv_type, abv_msg ) VALUES( ?, ?, ?, ?)";
    else
        query = L"UPDATE abcatvld SET abv_name = ?, abv_vald = ?, abv_type = ?, abv_msg = ? WHERE abv_name = ?";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    std::unique_ptr<SQLWCHAR[]> qryName( new SQLWCHAR[34] );
    memset( qryName.get(), '\0', 34 );
    uc_to_str_cpy( qryName.get(), name );
    auto qryRule = new SQLWCHAR[258];
    memset( qryRule, '\0', 258 );
    uc_to_str_cpy( qryRule, rule );
    auto qryType = (int) type;
    auto qryMessage = new SQLWCHAR[256];
    memset( qryMessage, '\0', 256 );
    uc_to_str_cpy( qryMessage, message );
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, 32, 0, qryName.get(), 0, &val1 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, 258, 0, qryRule, 0, &val2 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_SSHORT, SQL_INTEGER, 0, 0, &qryType, 0, &val3 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindParameter( m_hstmt, 4, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, 254, 0, &qryMessage, 0, &val4 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !isNew && !result )
    {
        ret = SQLBindParameter( m_hstmt, 5, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, 32, 0, qryName.get(), 0, &val5 );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        PTR value;
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    else
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    m_hstmt = 0;
    delete[] qryRule;
    qryRule = nullptr;
    delete[] qryMessage;
    qryMessage = nullptr;
    return result;
}

int ODBCDatabase::MonitorSchemaChanges(std::vector<std::wstring> &errorMsg)
{
    std::vector<std::wstring> queries;
    auto result = 0;
    SQLRETURN ret = SQL_SUCCESS;
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
//        queries.push_back( L"BEGIN TRANSACTION" );
        queries.push_back( L"IF EXISTS(SELECT * FROM sys.databases WHERE name = '" +  pimpl.m_dbName + L"' AND is_broker_enabled = 0) ALTER DATABASE " + pimpl.m_dbName + L" SET ENABLE_BROKER" );
        queries.push_back( L"IF NOT EXISTS(SELECT * FROM sys.service_queues WHERE name = 'EventNotificationQueue') CREATE QUEUE dbo.EventNotificationQueue" );
        queries.push_back( L"IF NOT EXISTS(SELECT * FROM sys.services WHERE name = '//" + pimpl.m_dbName + L"/EventNotificationService') CREATE SERVICE [//" + pimpl.m_dbName +L"/EventNotificationService] ON QUEUE dbo.EventNotificationQueue([http://schemas.microsoft.com/SQL/Notifications/PostEventNotification])" );
        queries.push_back( L"IF NOT EXISTS(SELECT * FROM sys.event_notifications WHERE name = 'SchemaChangeEventsTable') CREATE EVENT NOTIFICATION SchemaChangeEventsTable ON DATABASE FOR DDL_TABLE_EVENTS TO SERVICE '//" + pimpl.m_dbName + L"/EventNotificationService' , 'current database'" );
        queries.push_back( L"IF NOT EXISTS(SELECT * FROM sys.event_notifications WHERE name = 'SchemaChangeEventsIndex') CREATE EVENT NOTIFICATION SchemaChangeEventsIndex ON DATABASE FOR DDL_INDEX_EVENTS TO SERVICE '//" + pimpl.m_dbName + L"/EventNotificationService' , 'current database'" );
        queries.push_back( L"IF NOT EXISTS(SELECT * FROM sys.event_notifications WHERE name = 'SchemaChangeEventsView') CREATE EVENT NOTIFICATION SchemaChangeEventsView ON DATABASE FOR DDL_VIEW_EVENTS TO SERVICE '//" + pimpl.m_dbName + L"/EventNotificationService' , 'current database'" );
    }
    else if( pimpl.m_subtype == L"PostgreSQL" )
    {
    #if 0
        if( pimpl.m_versionMajor <= 9 && pimpl.m_versionMinor < 3 )
        {
        }
        else
        {
            queries.push_back( L"BEGIN" );
            queries.push_back( L"CREATE OR REPLACE FUNCTION __watch_schema_changes() RETURNS event_trigger LANGUAGE plpgsql AS $$ BEGIN NOTIFY tg_tag; END; $$;" );
            queries.push_back( L"CREATE EVENT TRIGGER schema_change_notify ON ddl_command_end WHEN TAG IN('CREATE TABLE', 'ALTER TABLE', 'DROP TABLE', 'CREATE INDEX', 'DROP INDEX') EXECUTE PROCEDURE __watch_schema_changes();" );
        }
    #endif
    }
    else if( pimpl.m_subtype == L"ACCESS" )
    {
        queries.push_back( L"BEGIN TRANSACTION" );
        queries.push_back( L"GRANT SELECT ON MSysObjects TO Admin;" );
    }
    if( !queries.empty() )
    {
        SQLRETURN retcode = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( retcode != SQL_SUCCESS && retcode != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        if( !result )
        {
            for( auto it = queries.begin(); it < queries.end(); ++it )
            {
                std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[(*it).size() + 2] );
                memset( qry.get(), '\0', (*it).size() + 2 );
                uc_to_str_cpy( qry.get(), (*it) );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                    break;
                }
            }
        }
        if( result )
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        else
        {
            ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    return result;
}

int ODBCDatabase::GetTablespacesList(std::vector<std::wstring> &list, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        SQLLEN ind;
        SQLWCHAR tbspaceName[256];
        std::wstring query = L"SELECT name FROM pg_tablespaces;";
        auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        if( !result )
        {
            auto qry = new SQLWCHAR[query.size() + 2];
            memset( qry, '\0', query.size() + 2 );
            uc_to_str_cpy( qry, query );
            ret = SQLExecDirect( m_hstmt, qry, SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            delete[] qry;
            qry = nullptr;
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &tbspaceName, 256, &ind );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
            {
                std::wstring tableSpace;
                str_to_uc_cpy( tableSpace, tbspaceName );
                list.push_back( tableSpace );
            }
        }
        if( !result )
        {
            ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            m_hstmt = 0;
        }
    }
    else
    {
        UNUSED( list );
        UNUSED( errorMsg );
    }
    return result;
}

int ODBCDatabase::GetTableFields(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &fields, std::vector<std::wstring> &errors)
{
    int result = 0;
    std::wstring fieldName;
    std::unique_ptr<SQLWCHAR[]> table_name = std::make_unique< SQLWCHAR[]>( table.length() + 2 );
    std::unique_ptr<SQLWCHAR[]> schema_name = std::make_unique<SQLWCHAR[]>( schema.length() + 2 );
    std::unique_ptr<SQLWCHAR[]> catalog_name = std::make_unique<SQLWCHAR[]>( catalog.size() + 2 );
    SQLWCHAR szColumnName[256];
    SQLLEN cbColumnName;
    uc_to_str_cpy( table_name.get(), table );
    uc_to_str_cpy( schema_name.get(), schema );
    uc_to_str_cpy( catalog_name.get(), catalog );
    auto ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errors, STMT_ERROR );
        result = 1;
    }
    if( !result )
    {
        if( pimpl.m_subtype != L"Oracle" )
            ret = SQLPrimaryKeys( m_hstmt, catalog_name.get(), SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
        else
            ret = SQLPrimaryKeys( m_hstmt, NULL, SQL_NTS, schema_name.get(), SQL_NTS, table_name.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errors, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, szColumnName, 256, &cbColumnName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errors, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
        {
            std::wstring pkFieldName;
            str_to_uc_cpy( pkFieldName, szColumnName );
            fields.push_back( pkFieldName );
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errors, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errors, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::EditPrimaryKey(const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, const std::vector<std::wstring> &newKey, std::shared_ptr<PKOptions> &opts, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    SQLLEN cbLen[6];
    cbLen[0] = cbLen[1] = cbLen[2] = cbLen[3] = cbLen[4] = cbLen[5] = SQL_NTS;
    SQLRETURN ret = SQL_SUCCESS;
    std::wstring query1, query2, query3, query4, query5;
    std::unique_ptr<SQLWCHAR[]> catalog( new SQLWCHAR[catalogName.length() + 2] ), schema( new SQLWCHAR[schemaName.length() + 2] ), table( new SQLWCHAR[tableName.length() + 2] );
    memset( catalog.get(), '\0', catalogName.length() + 2 );
    memset( schema.get(), '\0', schemaName.length() + 2 );
    memset( table.get(), '\0', tableName.length() + 2 );
    uc_to_str_cpy( catalog.get(), catalogName );
    uc_to_str_cpy( schema.get(), schemaName );
    uc_to_str_cpy( table.get(), tableName );
    SQLWCHAR pkName[256];
    std::wstring primaryKeyName;
    memset( pkName, '\0', 256 );
    if( pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        m_maxIdLen = 128;
        if( isLog )
        {
            // 1. Find constraint name
            if( pimpl.m_versionMajor >= 14 )
                query1 = L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = OBJECT_ID( CONCAT_WS( '.', ?, ?, ? ) )";
            else if( pimpl.m_versionMajor > 11 && pimpl.m_versionMajor < 14 )
                query1 = L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = OBJECT_ID( CONCAT( ?, '.', ?, '.', ? ) )";
            else
                query1= L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = (SELECT t.object_id FROM sys.tables t, sys.schemas s WHERE t.schema_id = s.schema_id AND t.name = ? AND s.name = ?)";
            // 2. Drop PK
            query2 = L"ALTER TABLE [" + catalogName + L"].[" + schemaName + L"].[" + tableName + L"] DROP CONSTRAINT ";
            // 3. Re-add PK
            query3 = L"ALTER TABLE [" + catalogName + L"].[" + schemaName + L"].[" + tableName + L"] ADD"; //name PRIMARY KEY(";
        }
        else
        {
            // 1. Find constraint name
            if( pimpl.m_versionMajor >= 14 )
                query1 = L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = OBJECT_ID(" + catalogName + L"." + schemaName + L"." + tableName + L") )";
            else if( pimpl.m_versionMajor > 11 && pimpl.m_versionMajor < 14 )
                query1 = L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = OBJECT_ID(" + catalogName + L"." + schemaName + L"." + tableName + L")";
            else
                query1= L"SELECT name FROM sys.key_constraints WHERE type = 'PK' AND parent_object_id = (SELECT t.object_id FROM sys.tables t, sys.schemas s WHERE t.schema_id = s.schema_id AND s.name = ? AND t.name = ?)";
            // 2. Drop PK
            query2 = L"ALTER TABLE [" + catalogName + L"].[" + schemaName + L"].[" + tableName + L"] DROP CONSTRAINT ";
            // 3. Re-add PK
            query3 = L"ALTER TABLE [" + catalogName + L"].[" + schemaName + L"].[" + tableName + L"] ADD"; //name PRIMARY KEY(";
        }
    }
    if( pimpl.m_subtype == L"PostgreSQL" )
    {
        m_maxIdLen = 63;
        if( isLog )
        {
            // 1. Find constraint name
            query1 = L"SELECT tc.constraint_name FROM information_schema.table_constraints tc, information_schema.key_column_usage kcu WHERE tc.constraint_name = kcu.constraint_name AND tc.table_schema = kcu.table_schema AND tc.table_name = kcu.table_name WHERE tc.constraint_type = 'PRIMARY KEY'AND tc.catalog_name = " + catalogName + L" AND tc.schema_name = " + schemaName + L"AND tc.table_name = " + tableName + L"; + \n\r";
            // 2. Drop PK
            query2 = L"ALTER TABLE " + catalogName + L"." + schemaName + L"." + tableName + L" DROP CONSTRAINT";
            // 3. Re-add PK
            query3 = L"ALTER TABLE " + catalogName + L"." + schemaName + L"." + tableName + L" ADD PRIMARY KEY(";
        }
        else
        {
            // 1. Find constraint name
            query1= L"SELECT tc.constraint_name FROM information_schema.table_constraints tc, information_schema.key_column_usage kcu WHERE tc.constraint_name = kcu.constraint_name AND tc.table_schema = kcu.table_schema AND tc.table_name = kcu.table_name AND tc.constraint_type = 'PRIMARY KEY'AND tc.constraint_catalog = ? AND tc.constraint_schema = ? AND tc.table_name = ?;";
            // 2. Drop PK
            query2 = L"ALTER TABLE " + catalogName + L"." + schemaName + L"." + tableName + L" DROP CONSTRAINT ";
            // 3. Re-add PK
            query3 = L"ALTER TABLE " + catalogName + L"." + schemaName + L"." + tableName + L" ADD PRIMARY KEY(";
        }
    }
    if( pimpl.m_subtype == L"MySQL" )
    {
        m_maxIdLen = 64;
        if( isLog )
        {
            // 1. Find constraint name
            query1 = L"SELECT tc.constraint_name FROM information_schema.table_constraints tc, information_schema.key_column_usage kcu WHERE tc.constraint_name = kcu.constraint_name AND tc.table_schema = kcu.table_schema AND tc.table_name = kcu.table_name WHERE tc.constraint_type = 'PRIMARY KEY'AND tc.schema_name = " + schemaName + L" AND tc.table_name = " + tableName + L";\n\r";
            // 2. Drop PK
            query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY";
            // 3. Re-add PK
            query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD PRIMARY KEY (column1, column2);";
        }
        else
        {
            // 1. Find constraint name
            query1 = L"SELECT tc.constraint_name FROM information_schema.table_constraints tc, information_schema.key_column_usage kcu WHERE tc.constraint_name = kcu.constraint_name AND tc.table_schema = kcu.table_schema AND tc.table_name = kcu.table_name AND tc.constraint_type = 'PRIMARY KEY'AND tc.table_schema = ? AND tc.table_name = ?;";
            // 2. Drop PK
            query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY";
            // 3. Re-add PK
            query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD PRIMARY KEY (column1, column2);";

        }
    }
    if( pimpl.m_subtype == L"Oracle" )
    {
        if( !isLog )
        {
            // 1. Fiind the constraint name
            query1 = L"SELECT constraint_name FROM user_constraints WHERE table_name = ? AND constraint_type = 'P';";
            // 2. Drop PK
            query2 = L"ALTER TABLE your_table DROP CONSTRAINT ?;";
            // 3. Re-add PK
            query3 = L"ALTER TABLE your_table ADD CONSTRAINT new_primary_key_constraint_name PRIMARY KEY (column1, column2, ...);";
        }
        else
        {
            // 1. Fiind the constraint name
            query1 = L"SELECT constraint_name FROM user_constraints WHERE table_name = ? AND constraint_type = 'P';";
            // 2. Drop PK
            query2 = L"ALTER TABLE your_table DROP CONSTRAINT ";
            // 3. Re-add PK
            query3 = L"ALTER TABLE your_table ADD CONSTRAINT new_primary_key_constraint_name PRIMARY KEY (column1, column2, ...);";
        }
    }
    if( pimpl.m_subtype == L"SQL Anywhere" )
    {
        m_maxIdLen = 128;
        if( !isLog )
        {
            query1 = L"SELECT si.index_name as IdxName, ISNULL( st.clustered_index_id, 0 ) as ClusteredIdxID FROM sys.systab st, sys.sysidx si, sys.sysuser u WHERE st.table_id = si.table_id AND si.index_category = 1 AND u.user_name = ? AND st.table_name = ? AND st.creator = u.user_id;";
            query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY ";
            query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD CONSTRAINT ";
        }
        else
        {
            query1 = L"SELECT si.index_name as IdxName, ISNULL( st.clustered_index_id, 0 ) as ClusteredIdxID FROM sys.systab st, sys.sysidx si, sys.sysuser u WHERE st.table_id = si.table_id AND si.index_category = 1 AND u.user_name = " + schemaName + L" AND st.table_name = " + tableName + L" AND st.creator = u.user_id;";
            query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY ";
            query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD CONSTRANT ";
        }
    }
    if( !isLog )
    {
        ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        if( isLog )
        {
            command += L"BEGIN";
            if( pimpl.m_subtype == L"Microsoft SQL Server" || pimpl.m_subtype == L"SQL Anywhere" )
                command += L" TRANSACTION";
            command += L"\n\r";
        }
        else
        {
            std::unique_ptr<SQLWCHAR[]> qry1( new SQLWCHAR[30] );
            memset( qry1.get(), '\0', 30 );
            uc_to_str_cpy( qry1.get(), L"BEGIN" );
            if( pimpl.m_subtype == L"Microsoft SQL Server" || pimpl.m_subtype == L"SQL Anywhere" )
                uc_to_str_cpy( qry1.get(), L" TRANSACTION" );
            ret = SQLExecDirect( m_hstmt, qry1.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query1.length() + 2] );
        memset( qry.get(), '\0', query1.length() + 2 );
        uc_to_str_cpy( qry.get(), query1 );
        if( isLog )
        {
            command += query1;
            primaryKeyName = opts->m_name;
        }
        else
        {
            if( !result )
            {
                ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( !result )
        {
            if( pimpl.m_subtype != L"MySQL" && pimpl.m_subtype != L"Oracle" && ( ( pimpl.m_subtype == L"Microsoft SQL Server" && pimpl.m_versionMajor > 11 ) || pimpl.m_subtype == L"PostgreSQL" ) )
            {
                ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, m_maxIdLen, 0, catalog.get(), 0, &cbLen[0] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            else
            {
                ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, m_maxIdLen, 0, schema.get(), 0, &cbLen[0] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( !result )
        {
            if( pimpl.m_subtype != L"MySQL" && pimpl.m_subtype != L"Oracle" && ( pimpl.m_subtype == L"Microsoft SQL Server" && pimpl.m_versionMajor > 11 || pimpl.m_subtype == L"PostgreSQL" ) )
            {
                ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, m_maxIdLen, 0, schema.get(), 0, &cbLen[2] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            else
            {
                ret = SQLBindParameter( m_hstmt, 2, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, m_maxIdLen, 0, table.get(), 0, &cbLen[2] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( !result && pimpl.m_subtype != L"MySQL" && pimpl.m_subtype != L"Oracle" && ( pimpl.m_subtype == L"Microsoft SQL Server" && pimpl.m_versionMajor > 11 || pimpl.m_subtype == L"PostgreSQL" ) )
        {
            ret = SQLBindParameter( m_hstmt, 3, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WCHAR, m_maxIdLen, 0, table.get(), 0, &cbLen[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLExecute( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_WCHAR, pkName, 512, &cbLen[4] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else if( ret == SQL_NO_DATA )
                primaryKeyName = L"";
            else
            {
                str_to_uc_cpy( primaryKeyName, pkName );
            }
        }
    }
    if( !result )
    {
        ret = SQLCloseCursor( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        if( !primaryKeyName.empty() )
        {
            if( pimpl.m_subtype != L"SQL Anywhere" )
                query2 += primaryKeyName;
            if( pimpl.m_subtype == L"PostgreSQL" )
            {
                auto options = dynamic_cast<PostgresPKOptions *>( opts.get() );
                if( options->m_cascade )
                    query2 += L" CASCADE";
            }
            if( isLog )
            {
                command += query2 + L"\n\r";
            }
            else
            {
                std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query2.length() + 2] );
                memset( qry.get(), '\0', query2.length() + 2 );
                uc_to_str_cpy( qry.get(), query2 );
                if( !result )
                {
                    ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                    {
                        GetErrorMessage( errorMsg, STMT_ERROR );
                        result = 1;
                    }
                }
            }
        }
    }
    if( !result && newKey.size() > 0 )
    {
        if( pimpl.m_subtype == L"Microsoft SQL Server" )
        {
            auto options = std::dynamic_pointer_cast<SQLServerPKOptions>( opts );
            if( !primaryKeyName.empty() )
                query3 += L" CONSTRAINT " + primaryKeyName;
            query3 += L" PRIMARY KEY";
            if( options && !options->m_isClustered )
                query3 += L" NONCLUSTERED";
            query3 += L"(";
            for( std::vector<std::wstring>::const_iterator it = newKey.begin(); it < newKey.end(); ++it )
            {
                query3 += (*it);
                if( it == newKey.end() - 1 )
                    query3 += L")";
                else
                    query3 += L",";
            }
            bool withPresent = false;
            std::wstring with = L" WITH(";
            if( options && options.get()->m_fill > 0 )
            {
                with += L" FILLFACTOR = ";
                with += std::to_wstring( options.get()->m_fill );
                withPresent = true;
            }
            if( options && options.get()->m_pad )
            {
                if( withPresent )
                    with += L",";
                with += L" PAD_INDEX = ON";
                withPresent = true;
            }
            if( options && options.get()->m_ignoreDup )
            {
                if( withPresent )
                    with += L",";
                with += L" IGNORE_DUP_KEY = ON";
                withPresent = true;
            }
            if( options && options.get()->m_norecomp )
            {
                if( withPresent )
                    with += L",";
                with += L" STATISTICS_NORECOMPUTE = ON";
                withPresent = true;
            }
            if( options && options.get()->m_incremental )
            {
                if( withPresent )
                    with += L",";
                with += L" STATISTICS_INCREMENTAL = ON";
                withPresent = true;
            }
            if( options && !options.get()->m_rowLocks )
            {
                if( withPresent )
                    with += L",";
                with += L" ALLOW_ROW_LOCKS = OFF";
                withPresent = true;
            }
            if( options && !options.get()->m_pageLocks )
            {
                if( withPresent )
                    with += L",";
                with += L" ALLOW_PAGE_LOCKS = OFF";
                withPresent = true;
            }
            if( options && options.get()->m_sequential )
            {
                if( withPresent )
                    with += L",";
                with += L" OPTIMIZE_FOR_SEQUENTIAL_KEY = ON";
                withPresent = true;
            }
            if( options && options.get()->m_delay > 0 )
            {
                if( withPresent )
                    with += L",";
                with += L" COMPRESSION_DELAY = " + std::to_wstring( options.get()->m_delay );
                withPresent = true;
            }
            if( options && options.get()->m_desc != L"NONE" )
            {
                if( withPresent )
                    with += L",";
                with += L" DATA_COMPRESSION = " + options.get()->m_desc;
                withPresent = true;
            }
            if( withPresent )
                with += L" )";
            if( withPresent )
                query3 += with;
        }
        if( pimpl.m_subtype == L"PostgreSQL" )
        {
            auto options = std::dynamic_pointer_cast<PostgresPKOptions>( opts );
            std::vector<std::wstring> included, storage;
            std::wstring temp;
            if( options )
            {
                options.get()->m_includeColumns.erase( 0, 1 );
                options.get()->m_includeColumns.pop_back();
                options.get()->m_storage.pop_back();
                options.get()->m_storage.erase( 0, 1 );
                if( !options.get()->m_includeColumns.empty() )
                {
                    std::wstringstream stream( options.get()->m_includeColumns );
                    while( std::getline( stream, temp, L',' ) )
                    {
                        auto first = temp.find_first_not_of( L' ' );
                        auto last = temp.find_last_not_of( L' ' );
                        temp.erase( 0, first );
                        temp.erase( last - first + 1 );
                        included.push_back( temp );
                    }
                    if( included.empty() )
                        included.push_back( options.get()->m_includeColumns );
                }
                if( !options.get()->m_storage.empty() )
                {
                    std::wstringstream stream( options.get()->m_storage );
                    while( std::getline( stream, temp, L',' ) )
                        storage.push_back( temp );
                    if( storage.empty() )
                        storage.push_back( options.get()->m_storage );
                }
            }
            for( std::vector<std::wstring>::const_iterator it = newKey.begin(); it < newKey.end(); ++it )
            {
                if( std::find( included.begin(), included.end(), (*it) ) == included.end() )
                {
                    query3 += (*it);
                    if( it == newKey.end() - 1 )
                    {
                        if( options && options.get()->m_withoutOverlaps )
                            query3 += L" WITHOUT OVERLAPS";
                        query3 += L")";
                    }
                    else
                        query3 += L",";
                }
            }
            if( included.size() > 0 )
            {
                query3 += L" INCLUDE(";
                for( std::vector<std::wstring>::iterator it = included.begin(); it < included.end(); ++it )
                {
                    query3 += (*it);
                    if( it == included.end() - 1 )
                        query3 += L")";
                    else
                        query3 += L",";
                }
            }
            if( storage.size() > 0 )
            {
                query3 += L" WITH(";
                for( std::vector<std::wstring>::iterator it = storage.begin(); it < storage.end(); ++it )
                {
                    query3 += (*it);
                    if( it == storage.end() - 1 )
                        query3 += L")";
                    else
                        query3 += L",";
                }
            }
            if( options.get()->m_tablespace != L"default" )
                query3 += L" USING INDEX TABLESPACE " + options.get()->m_tablespace;
        }
        if( pimpl.m_subtype == L"SQL Anywhere" )
        {
            auto options = dynamic_cast<SQLAnywherePKOptions *>( opts.get() );
            query3 += primaryKeyName + L" PRIMARY KEY";
            if( options && options->m_isClustered )
                query3 += L" CLUSTERED";
            query3 += L"(";
            for( std::vector<std::wstring>::const_iterator it = newKey.begin(); it < newKey.end(); ++it )
            {
                query3 += (*it);
                if( it == newKey.end() - 1 )
                    query3 += L")";
                else
                    query3 += L",";
            }
        }
        if( isLog )
        {
            command += query3 + L"\n\r";
        }
        else
        {
            std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query3.length() + 2] );
            memset( qry.get(), '\0', query3.length() + 2 );
            uc_to_str_cpy( qry.get(), query3 );
            if( !result )
            {
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[10] );
        memset( qry.get(), '\0', 10 );
        uc_to_str_cpy( qry.get(), L"COMMIT" );
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    else
    {
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[10] );
        memset( qry.get(), '\0', 10 );
        uc_to_str_cpy( qry.get(), L"ROLLBACK" );
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    return result;
}

int ODBCDatabase::GetCreateDBOptions(CreateDBOptions &options, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query1, query2, query3, query4, query5;
    SQLLEN ind[6];
    auto ret = SQLAllocHandle(  SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( !result && pimpl.m_subtype == L"MySQL" )
    {
        static_cast<MySQLCreateDBOptions &>( options ).m_charSets.emplace_back( new CharSet( std::make_tuple( L"Default", L"Default", L"Default" ) ) );
        static_cast<MySQLCreateDBOptions &>( options ).m_collations[L"Default"].push_back( std::make_tuple( L"Default", true, true ) );
        SQLWCHAR setName[64], colName[64], setDesc[128], isDefault[5], isCompiled[5];
        query1 = L"SELECT character_set_name, default_collate_name, description FROM information_schema.character_sets";
        query2 = L"SELECT collation_name, character_set_name, is_default, is_compiled FROM information_schema.collations";
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query1.length() + 2] );
        memset( qry.get(), '\0', query1.length() + 2 );
        uc_to_str_cpy( qry.get(), query1 );
        if( !result )
        {
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &setName, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &colName, 64, &ind[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, &setDesc, 128, &ind[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1, param2, param3;
                str_to_uc_cpy( param1, setName );
                str_to_uc_cpy( param2, colName );
                str_to_uc_cpy( param3, setDesc );
                static_cast<MySQLCreateDBOptions &>( options ).m_charSets.emplace_back( new CharSet( std::make_tuple( param1, param2, param3 ) ) );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        qry.reset( new SQLWCHAR[query2.length() + 2] );
        memset( qry.get(), '\0', query2.length() + 2 );
        uc_to_str_cpy( qry.get(), query2 );
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &colName, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &setName, 64, &ind[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, &isDefault, 5, &ind[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, &isCompiled, 5, &ind[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1, param2, param3, param4;
                str_to_uc_cpy( param1, setName );
                str_to_uc_cpy( param2, colName );
                str_to_uc_cpy( param3, isDefault );
                str_to_uc_cpy( param4, isCompiled );
                static_cast<MySQLCreateDBOptions &>( options ).m_collations[param1].push_back( std::make_tuple( param2, param3 == L"Y", param4 == L"Y" ) );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    if( !result && pimpl.m_subtype == L"PostgreSQL" )
    {
        SQLWCHAR column[64], space[64], encoding[64], collation[64], ctype[64];
        static_cast<PostgresCreateDBOptions &>( options ).m_roles.push_back( L"Default" );
        static_cast<PostgresCreateDBOptions &>( options ).m_templates.push_back( L"Default" );
        static_cast<PostgresCreateDBOptions &>( options ).m_encodings.push_back( L"Default" );
        static_cast<PostgresCreateDBOptions &>( options ).m_collations.push_back( std::make_tuple( L"Default", L"Default" ) );
        static_cast<PostgresCreateDBOptions &>( options ).m_ctypes.push_back( std::make_tuple( L"Default", L"Default" ) );
        static_cast<PostgresCreateDBOptions &>( options ).m_tablespaces.push_back( L"Default" );
        query1 = L"SELECT rolname FROM pg_roles";
        query2 = L"SELECT datname FROM pg_database WHERE datistemplate = true;";
        query3 = L"SELECT pg_encoding_to_char( conforencoding ) AS name FROM pg_conversion";
        query4 = L"SELECT collname, collencoding, collprovider collctype FROM pg_collation";
        query5 = L"SELECT spcname FROM pg_tablespace";
        std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query1.length() + 2] );
        memset( qry.get(), '\0', query1.length() + 2 );
        uc_to_str_cpy( qry.get(), query1 );
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &column, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1;
                str_to_uc_cpy( param1, column );
                static_cast<PostgresCreateDBOptions &>( options ).m_roles.push_back( param1 );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query2.length() + 2] );
            memset( qry.get(), '\0', query2.length() + 2 );
            uc_to_str_cpy( qry.get(), query2 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &column, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1;
                str_to_uc_cpy( param1, column );
                static_cast<PostgresCreateDBOptions &>( options ).m_templates.push_back( param1 );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query3.length() + 2] );
            memset( qry.get(), '\0', query3.length() + 2 );
            uc_to_str_cpy( qry.get(), query3 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, encoding, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1;
                str_to_uc_cpy( param1, encoding );
                static_cast<PostgresCreateDBOptions &>( options ).m_encodings.push_back( param1 );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query4.length() + 2] );
            memset( qry.get(), '\0', query4.length() + 2 );
            uc_to_str_cpy( qry.get(), query4 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, collation, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, ctype, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, encoding, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1, param2, param3;
                str_to_uc_cpy( param1, collation );
                str_to_uc_cpy( param2, ctype );
                str_to_uc_cpy( param3, encoding );
                static_cast<PostgresCreateDBOptions &>( options ).m_collations.push_back( std::make_tuple( param1, param3 ) );
                static_cast<PostgresCreateDBOptions &>( options ).m_ctypes.push_back( std::make_tuple( param2, param3 ) );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query5.length() + 2] );
            memset( qry.get(), '\0', query5.length() + 2 );
            uc_to_str_cpy( qry.get(), query5 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, space, 64, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt ) )
            {
                std::wstring param1;
                str_to_uc_cpy( param1, space );
                static_cast<PostgresCreateDBOptions &>( options ).m_tablespaces.push_back( param1 );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    if( !result && pimpl.m_subtype == L"Microsoft SQL Server" )
    {
        std::unique_ptr<SQLWCHAR[]> qry;
        SQLWCHAR name[128], desc[128];
        SQLWCHAR user[1024];
        SQLLEN cbName = SQL_NTS, cbOptions[20] = { 0 };
        int lcid, langid;
        if( SQLServerGetDefaultDataPath( static_cast<SQLServerCreateDBOptions &>( options ).m_defaultDir, errorMsg ) )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        std::wstring query6, query7, query8, query9, query10, query11, query12, query13;
        std::wstring query30, query31, query32, query33, query34, query35, query36, query37, query38, query39, query40, query41;
        if( !result )
        {
            query1 = L"SELECT name FROM sys.fn_helpcollations()";
            query2 = L"SELECT lcid, name FROM sys.fulltext_languages ORDER BY lcid";
            query3 = L"SELECT lcid, name FROM sys.syslanguages";
            query4 = L"SELECT SUSER_SNAME();";
            query5 = L"SELECT is_auto_close_on, is_auto_create_stats_on, is_auto_shrink_on, is_auto_update_stats_on, is_auto_update_stats_async_on FROM sys.databases";
            query6 = L"SELECT c.value FROM sys.configurations c WHERE c.name = 'default full-text language'";
            query7 = L"SELECT l.name FROM sys.syslanguages l WHERE l.lcid = ?";
            query8 = L"SELECT value_in_use FROM sys.configurations WHERE name = 'nested triggers'";
            query9 = L"SELECT value_in_use FROM sys.configurations WHERE name = 'transform noise words'";
            query10 = L"SELECT value_in_use FROM sys.configurations WHERE name = 'two digit year cutoff'";
            query11 = L"SELECT is_cursor_close_on_commit_on FROM sys.databases";
            query12 = L"SELECT snapshot_isolation_state, is_ansi_null_default_on, is_ansi_nulls_on, is_ansi_padding_on, is_ansi_warnings_on, is_arithabort_on, is_concat_null_yields_null_on, is_db_chaining_on, is_date_correlation_on, is_read_committed_snapshot_on, is_numeric_roundabort_on, is_parameterization_forced, is_quoted_identifier_on, is_recursive_triggers_on, is_trustworthy_on, page_verify_option, target_recovery_time_in_seconds, is_broker_enabled, is_honor_broker_priority_on FROM sys.databases WHERE name = 'model'";
            query13 = L"SELECT value_in_use FROM sys.configurations WHERE name = 'cross db ownership chaining'";
            query30 = L"SELECT CASE SERVERPROPERTY('IsIntegratedSecurityOnly')  WHEN 1 THEN 'Windows Authentication' WHEN 0 THEN 'Windows and SQL Server Authentication (Mixed Mode)' END AS [Authentication Mode]";
            query31 = L"SELECT @@SPID";
            query32 = L"SELECT CONNECTIONPROPERTY( 'net_transport' )";
            query33 = L"SELECT value_in_use FROM sys.configurations WHERE name = 'network packet size (B)'";
            query34 = L"SELECT encrypt_option FROM sys.dm_exec_connections WHERE session_id = @@SPID";
            query35 = L"SELECT SERVERPROPERTY('Edition') AS Edition, SERVERPROPERTY('ProductVersion') AS ProductVersion";
            query36 = L"SELECT @@SERVERNAME";
            query37 = L"SELECT @@SERVICENAME, @@LANGUAGE, CONVERT(varchar(256), SERVERPROPERTY('Collation')), SERVERPROPERTY('MachineName')";
            if( GetTableVector().m_versionMajor >= 14  )
                query38 = L"SELECT CASE WHEN CHARINDEX('NT', @@VERSION) = 0 THEN 'Windows Server' ELSE 'NT' END, SELECT CASE WHEB CAST( SERVERPROPERTY( 'Edition' AS NVARCHAE( 100 ) ) LIKE '%64-bit%' THEN 'NT 32-bit' ELSE '64-bit'";
            else
                query38 = L"SELECT CASE WHEN CHARINDEX('NT', @@VERSION) = 0 THEN 'Windows Server' ELSE 'NT' END, CASE WHEN @@VERSION LIKE '%<X64>%' THEN 'x64' ELSE '32' END";
            query39 = L"SELECT windows_release FROM sys.dm_os_windows_info";
            query40 = L"SELECT cpu_count FROM sys.dm_os_sys_info";
            query41 = L"SELECT total_physical_memory_kb / 1024 FROM sys.dm_os_sys_memory";
            static_cast<SQLServerCreateDBOptions &>( options ).m_collations.push_back( L"<default>" );
            qry.reset( new SQLWCHAR[query1.length() + 2] );
            memset( qry.get(), '\0', query1.length() + 2 );
            uc_to_str_cpy( qry.get(), query1 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, name, 128, &ind[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt) )
            {
                std::wstring param1;
                str_to_uc_cpy( param1, name );
                static_cast<SQLServerCreateDBOptions &>( options ).m_collations.push_back( param1 );
            }
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( pimpl.m_versionMajor > 11 )
        {
            static_cast<SQLServerCreateDBOptions &>( options ).m_fullTextSearch.push_back( std::make_tuple( 0, L"Default" ) );
            if( !result )
            {
                qry.reset( new SQLWCHAR[query2.length() + 2] );
                memset( qry.get(), '\0', query2.length() + 2 );
                uc_to_str_cpy( qry.get(), query2 );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLBindCol( m_hstmt, 1, SQL_C_ULONG, &lcid, 0, &ind[0] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, desc, 128, &ind[1] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt) )
                {
                    std::wstring param2;
                    str_to_uc_cpy( param2, desc );
                    static_cast<SQLServerCreateDBOptions &>( options ).m_fullTextSearch.push_back( std::make_tuple( lcid, param2 ) );
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            memset( desc, '\0', 128 );
            if( !result )
            {
                ret = SQLCloseCursor( m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                qry.reset( new SQLWCHAR[query3.length() + 2] );
                memset( qry.get(), '\0', query3.length() + 2 );
                uc_to_str_cpy( qry.get(), query3 );
                ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLBindCol( m_hstmt, 1, SQL_C_ULONG, &langid, 0, &ind[0] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, desc, 128, &ind[1] );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            static_cast<SQLServerCreateDBOptions &>( options ).m_langs.push_back( std::make_tuple( 0, L"Default" ) );
            if( !result )
            {
                for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ); ret = SQLFetch( m_hstmt) )
                {
                    std::wstring param2;
                    str_to_uc_cpy( param2, desc );
                    static_cast<SQLServerCreateDBOptions &>( options ).m_langs.push_back( std::make_tuple( langid, param2 ) );
                }
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
            if( !result )
            {
                ret = SQLCloseCursor( m_hstmt );
                if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
                {
                    GetErrorMessage( errorMsg, STMT_ERROR );
                    result = 1;
                }
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query4.length() + 2] );
            memset( qry.get(), '\0', query4.length() + 2 );
            uc_to_str_cpy( qry.get(), query4 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &name, 1024, &cbName );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            SQLFetch( m_hstmt );
            if( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO )
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connectedUser, name );
            else
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query5.length() + 2] );
            memset( qry.get(), '\0', query5.length() + 2 );
            uc_to_str_cpy( qry.get(), query5 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.isAutoClose, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 2, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.isAutoCreateStat, 0, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 3, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.isAutoShrink, 0, &cbOptions[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 4, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.isAutoUpdateStat, 0, &cbOptions[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 5, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.isAutoUpdateStatAsnc, 0, &cbOptions[4] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query6.length() + 2] );
            memset( qry.get(), '\0', query6.length() + 2 );
            uc_to_str_cpy( qry.get(), query6 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.defaultFulltextLCID, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query7.length() + 2] );
            memset( qry.get(), '\0', query7.length() + 2 );
            uc_to_str_cpy( qry.get(), query7 );
            ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindParameter( m_hstmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.defaultFulltextLCID, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLExecute( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR langName[130];
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &langName, 130, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_options.defaultLanguage, langName );
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query8.length() + 2] );
            memset( qry.get(), '\0', query8.length() + 2 );
            uc_to_str_cpy( qry.get(), query8 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.nestedTriggers, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query9.length() + 2] );
            memset( qry.get(), '\0', query9.length() + 2 );
            uc_to_str_cpy( qry.get(), query9 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.transformNoise, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query10.length() + 2] );
            memset( qry.get(), '\0', query10.length() + 2 );
            uc_to_str_cpy( qry.get(), query10 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.twoDigitYear, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query11.length() + 2] );
            memset( qry.get(), '\0', query11.length() + 2 );
            uc_to_str_cpy( qry.get(), query11 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.closeCursor, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query12.length() + 2] );
            memset( qry.get(), '\0', query12.length() + 2 );
            uc_to_str_cpy( qry.get(), query12 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.snapshotIsolation, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[1] = 0;
            ret = SQLBindCol( m_hstmt, 2, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.ansinulldefault, 0, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[2] = 0;
            ret = SQLBindCol( m_hstmt, 3, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.ansinullenabled, 0, &cbOptions[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[3] = 0;
            ret = SQLBindCol( m_hstmt, 4, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.ansipadding, 0, &cbOptions[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[4] = 0;
            ret = SQLBindCol( m_hstmt, 5, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.ansiwarnings, 0, &cbOptions[4] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[5] = 0;
            ret = SQLBindCol( m_hstmt, 6, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.arithabort, 0, &cbOptions[5] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[6] = 0;
            ret = SQLBindCol( m_hstmt, 7, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.concatnull, 0, &cbOptions[6] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[7] = 0;
            ret = SQLBindCol( m_hstmt, 8, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.dbchain, 0, &cbOptions[7] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[8] = 0;
            ret = SQLBindCol( m_hstmt, 9, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.datecorrelation, 0, &cbOptions[8] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[9] = 0;
            ret = SQLBindCol( m_hstmt, 10, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.readcomittedsnapshot, 0, &cbOptions[9] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[10] = 0;
            ret = SQLBindCol( m_hstmt, 11, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.numericroundabort, 0, &cbOptions[10] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[11] = 0;
            ret = SQLBindCol( m_hstmt, 12, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.parameterization, 0, &cbOptions[11] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[12] = 0;
            ret = SQLBindCol( m_hstmt, 13, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.quotedidentifiers, 0, &cbOptions[12] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[13] = 0;
            ret = SQLBindCol( m_hstmt, 14, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.recursivetriggers, 0, &cbOptions[13] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[14] = 0;
            ret = SQLBindCol( m_hstmt, 15, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.trustworthy, 0, &cbOptions[14] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[15] = 0;
            ret = SQLBindCol( m_hstmt, 16, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.pageverify, 0, &cbOptions[15] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[16] = 0;
            ret = SQLBindCol( m_hstmt, 17, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.targetrecovery, 0, &cbOptions[16] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[17] = 0;
            ret = SQLBindCol( m_hstmt, 18, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.servicebroker, 0, &cbOptions[17] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[18] = 0;
            ret = SQLBindCol( m_hstmt, 19, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.brokerpriority, 0, &cbOptions[18] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query13.length() + 2] );
            memset( qry.get(), '\0', query13.length() + 2 );
            uc_to_str_cpy( qry.get(), query13 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &static_cast<SQLServerCreateDBOptions &>( options ).m_options.dbchainEnabled, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query30.length() + 2] );
            memset( qry.get(), '\0', query30.length() + 2 );
            uc_to_str_cpy( qry.get(), query30 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR auth[100];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &auth, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_mode, auth );
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query31.length() + 2] );
            memset( qry.get(), '\0', query31.length() + 2 );
            uc_to_str_cpy( qry.get(), query31 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_spid, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query32.length() + 2] );
            memset( qry.get(), '\0', query32.length() + 2 );
            uc_to_str_cpy( qry.get(), query32 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR protocol[100];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &protocol, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_protocol, protocol );
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query33.length() + 2] );
            memset( qry.get(), '\0', query33.length() + 2 );
            uc_to_str_cpy( qry.get(), query33 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_packetSize, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            SQLINTEGER cbOptions = 0;
            ret = SQLGetConnectAttr( m_hdbc, SQL_ATTR_LOGIN_TIMEOUT, (SQLPOINTER) &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_timeout, 0, &cbOptions );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            SQLINTEGER cbOptions;
            ret = SQLGetStmtAttr( m_hstmt, SQL_ATTR_QUERY_TIMEOUT, (SQLPOINTER) &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_execTimeout, 0, &cbOptions );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query34.length() + 2] );
            memset( qry.get(), '\0', query34.length() + 2 );
            uc_to_str_cpy( qry.get(), query34 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR encryption[40];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &encryption, 40, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            std::wstring temp;
            static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_encrypted = false;
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                str_to_uc_cpy( temp, encryption );
                if( temp == L"TRUE" )
                    static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_encrypted = true;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query35.length() + 2] );
            memset( qry.get(), '\0', query35.length() + 2 );
            uc_to_str_cpy( qry.get(), query35 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR productName[100], version[20];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &productName, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[2] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &version, 20, &cbOptions[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_productName = L"Microsoft SQL Server ";
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_productName, productName );
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_productVersion, version );
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query36.length() + 2] );
            memset( qry.get(), '\0', query36.length() + 2 );
            uc_to_str_cpy( qry.get(), query36 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR serverName[100];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &serverName, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_serverName, serverName );
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query37.length() + 2] );
            memset( qry.get(), '\0', query37.length() + 2 );
            uc_to_str_cpy( qry.get(), query37 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR instanceName[100], language[100], collation[256], hostName[256];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &instanceName, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[2] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &language, 100, &cbOptions[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[3] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, &collation, 256, &cbOptions[3] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[4] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, &hostName, 256, &cbOptions[4] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_instanceName, instanceName );
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_language, language );
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_collation, collation );
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_hostName, hostName );
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query38.length() + 2] );
            memset( qry.get(), '\0', query38.length() + 2 );
            uc_to_str_cpy( qry.get(), query38 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR platform[30], bitness[10];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &platform, 30, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[2] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &bitness, 10, &cbOptions[2] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_platform, platform );
                static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_platform += L" ";
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_platform, bitness );
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query39.length() + 2] );
            memset( qry.get(), '\0', query39.length() + 2 );
            uc_to_str_cpy( qry.get(), query39 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        SQLWCHAR osVersion[100];
        if( !result )
        {
            cbOptions[1] = SQL_NTS;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &osVersion, 100, &cbOptions[1] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
            else
            {
                str_to_uc_cpy( static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_osVersion, osVersion );
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query40.length() + 2] );
            memset( qry.get(), '\0', query40.length() + 2 );
            uc_to_str_cpy( qry.get(), query40 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_cpuCount, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            qry.reset( new SQLWCHAR[query41.length() + 2] );
            memset( qry.get(), '\0', query41.length() + 2 );
            uc_to_str_cpy( qry.get(), query41 );
            ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            cbOptions[0] = 0;
            ret = SQLBindCol( m_hstmt, 1, SQL_C_SLONG, &static_cast<SQLServerCreateDBOptions &>( options ).m_connection.m_ram, 0, &cbOptions[0] );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLFetch( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
        if( !result )
        {
            ret = SQLCloseCursor( m_hstmt );
            if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
            {
                GetErrorMessage( errorMsg, STMT_ERROR );
                result = 1;
            }
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    if( !result )
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    else
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    return result;
}

int ODBCDatabase::GetDriverNameFromConfigFile(const std::wstring &desc, std::wstring &driverName)
{
    int result = 0;
    SQLWCHAR entry[10];
    SQLWCHAR defValue[50];
    SQLWCHAR retBuffer[256];
    SQLWCHAR fileName[16];
    memset( defValue, '\0', 50 );
    memset( entry, '\0', 10 );
    uc_to_str_cpy( entry, L"Driver" );
    uc_to_str_cpy( fileName, L"odbcinst.ini" );
    std::unique_ptr<SQLWCHAR[]> dsn( new SQLWCHAR[desc.length() + 2] );
    memset( dsn.get(), '\0', desc.length() + 2 );
    uc_to_str_cpy( dsn.get(), desc );
    int ret = SQLGetPrivateProfileString( dsn.get(), entry, defValue, retBuffer, 256, fileName );
    if( ret > 0 )
        str_to_uc_cpy( driverName, retBuffer );
    return result;
}

int ODBCDatabase::GetDSNKeys(const std::wstring &dsn, std::map<std::wstring, std::wstring> &values)
{
    std::vector<std::wstring> errorMsg;
    int result = 0;
    SQLWCHAR *ptr;
    SQLWCHAR defValue[50];
    SQLWCHAR retBuffer[1024];
    SQLWCHAR fileName[16];
    SQLWCHAR value[1024];
    memset( defValue, '\0', 50 );
    memset( retBuffer, '\0', 1024 );
    memset( value, '\0', 1024 );
    uc_to_str_cpy( fileName, L"odbc.ini" );
    std::unique_ptr<SQLWCHAR[]> dsnValue( new SQLWCHAR[dsn.length() + 2] );
    memset( dsnValue.get(), '\0', dsn.length() + 2 );
    uc_to_str_cpy( dsnValue.get(), dsn );
    int ret = SQLGetPrivateProfileString( dsnValue.get(), nullptr, defValue, retBuffer, 1024, fileName );
    if( ret > 0 )
    {
        ptr = retBuffer;
        while( mystrlen( ptr ) > 0 )
        {
            std::wstring value1, value2;
            str_to_uc_cpy( value1, ptr );
            ret = SQLGetPrivateProfileString( dsnValue.get(), ptr, defValue, value, 1024, fileName );
            str_to_uc_cpy( value2, value );
            values[value1] = value2;
            ptr += mystrlen( ptr ) + 1;
        }
    }
    else
    {
        GetDSNErrorMessage( errorMsg );
        result = 1;
    }
    return result;
}

int ODBCDatabase::mystrlen(SQLWCHAR *ptr)
{
    int len = 0;
    while( *ptr++ )
        len++;
    return len;
}

int ODBCDatabase::SaveDSNData(const std::wstring &dsn, const std::map<std::wstring, std::wstring> &values, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    UWORD mode;
    BOOL res = SQLGetConfigMode( &mode );
    if( !res )
    {
        GetDSNErrorMessage( errorMsg );
        result = 1;
    }
    if( !result )
    {
        res = SQLSetConfigMode( ODBC_BOTH_DSN );
        if( !res )
        {
            GetDSNErrorMessage( errorMsg );
            result = 1;
        }
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> fName( new SQLWCHAR[10] );
        std::unique_ptr<SQLWCHAR[]> name( new SQLWCHAR[dsn.length() + 2] );
        memset( fName.get(), '\0', 10 );
        memset( name.get(), '\0', dsn.length() + 2 );
        uc_to_str_cpy( fName.get(), L"odbc.ini" );
        uc_to_str_cpy( name.get(), dsn );
        for( auto value: values )
        {
            std::unique_ptr<SQLWCHAR[]> key( new SQLWCHAR[value.first.length() + 2] );
            std::unique_ptr<SQLWCHAR[]> val( new SQLWCHAR[value.second.length() + 2] );
            memset( key.get(), '\0', value.first.length() + 2 );
            memset( val.get(), '\0', value.second.length() + 2 );
            uc_to_str_cpy( key.get(), value.first );
            uc_to_str_cpy( val.get(), value.second );
            res = SQLWritePrivateProfileString( name.get(), key.get(), val.get(), fName.get() );
            if( !res )
            {
                GetDSNErrorMessage( errorMsg );
                result = 1;
            }
        }
    }
    if( !result )
    {
        res = SQLSetConfigMode( mode );
        if( !res )
        {
            GetDSNErrorMessage( errorMsg );
            result = 1;
        }
    }
    return result;
}

int ODBCDatabase::ConnectionTest(const std::wstring &dsn, const std::wstring &uid, const std::wstring &password, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    RETCODE ret;
    if( m_env == 0 )
    {
        ret = SQLAllocHandle( SQL_HANDLE_ENV, SQL_NULL_HENV, &m_env );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            result = 1;
            GetErrorMessage( errorMsg, ENV_ERROR );
        }
    }
    if( !result && m_hdbc == 0 )
    {
        ret = SQLAllocHandle( SQL_HANDLE_DBC, m_env, &m_hdbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        std::unique_ptr<SQLWCHAR[]> name( new SQLWCHAR[dsn.length() + 2] );
        std::unique_ptr<SQLWCHAR[]> user( new SQLWCHAR[uid.length() + 2] );
        std::unique_ptr<SQLWCHAR[]> pwd( new SQLWCHAR[password.length() + 2] );
        memset( name.get(), '\0', dsn.length() + 2 );
        memset( user.get(), '\0', uid.length() + 2 );
        memset( pwd.get(), '\0', password.length() + 2 );
        uc_to_str_cpy( name.get(), dsn );
        uc_to_str_cpy( user.get(), uid );
        uc_to_str_cpy( pwd.get(), password );
        ret = SQLConnect( m_hdbc, name.get(), dsn.length() + 2, user.get(), uid.length(), pwd.get(), password.length() );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_DBC, m_hdbc );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
        m_hdbc = 0;
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_ENV, m_env );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, ENV_ERROR );
            result = 1;
        }
        m_env = 0;
    }
    return result;
}

int ODBCDatabase::GetFieldStyles(std::map<std::wstring, std::vector<std::shared_ptr<EditStyleSet> > > &styles, std::vector<std::wstring> &errorMsg)
{
    SQLWCHAR styleName[32], work[33], styleStyle[255];
    int styleType = 0, seqn = 0, flag = 0;
    SQLLEN cbStyleName = SQL_NTS, cbStyleType = 0, cbSeqn = 0, cbFlag = 0, cbWork = SQL_NTS, cbStyleStyle = SQL_NTS;
    int result = 0;
    std::wstring query = L"SELECT abe_name, abe_type, abe_seqn, abe_edit, abe_flag, abe_work FROM abcatedt";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &styleName, sizeof( styleName ), &cbStyleName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 2, SQL_C_USHORT, &styleType, 0, &cbStyleType );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 3, SQL_C_USHORT, &seqn, 0, &cbSeqn );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, &styleStyle, sizeof( styleStyle ), &cbStyleStyle );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 5, SQL_C_SLONG, &flag, 0, &cbFlag );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 6, SQL_C_WCHAR, &work, sizeof( 33 ), &cbWork );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
    {
        std::wstring name, style, styleWork;
        str_to_uc_cpy( name, styleName );
        str_to_uc_cpy( styleWork, work );
        str_to_uc_cpy( style, styleStyle );
        styles[name].emplace_back( std::make_shared<EditStyleSet>( styleType, seqn, style, flag, styleWork ) );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
    {
        GetErrorMessage( errorMsg, STMT_ERROR );
        result = 1;
    }
    if( result == 1 )
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    }
    else
    {
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    }
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::GetValidatorStyle(std::vector<std::shared_ptr<ValidatorSet> > &validators, std::vector<std::wstring> &errorMsg)
{
    int result = 0, type = 0;
    SQLLEN cbType = 0, cbValidatorName = SQL_NTS, cbValidatorCondition = SQL_NTS, cbError = SQL_NTS;
    SQLWCHAR validatorName[32], validatorCondition[254], error[254];
    std::wstring query = L"SELECT abv_type, abv_name, abv_vald, abv_msg FROM abcatvld";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2] );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    auto ret = SQLAllocHandle( SQL_HANDLE_STMT, m_hdbc, &m_hstmt );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    if( !result )
    {
        ret = SQLPrepare( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLExecute( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 1, SQL_C_SSHORT, &type, 0, &cbType );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 2, SQL_C_WCHAR, &validatorName, sizeof( validatorName ), &cbValidatorName );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 3, SQL_C_WCHAR, &validatorCondition, sizeof( validatorCondition ), &cbValidatorCondition );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 4, SQL_C_WCHAR, &error, 254, &cbError );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        for( ret = SQLFetch( m_hstmt ); ( ret == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO ) && ret != SQL_NO_DATA; ret = SQLFetch( m_hstmt ) )
        {
            std::wstring validName, condition, errorMessage;
            str_to_uc_cpy( validName, validatorName );
            str_to_uc_cpy( condition, validatorCondition );
            str_to_uc_cpy( errorMessage, error  );
            validators.emplace_back( std::make_shared<ValidatorSet>( std::make_tuple( type, validName, condition, errorMessage ) ) );
            validName = L"";
            condition = L"";
            errorMessage = L"";
        }
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFreeHandle( SQL_HANDLE_STMT, m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        m_hstmt = 0;
    }
    return result;
}

int ODBCDatabase::SQLServerGetDefaultDataPath(std::wstring &defPath, std::vector<std::wstring> &errorMsg)
{
    SQLRETURN ret;
    int result = 0;
    SQLWCHAR path[254];
    SQLLEN cbPath = SQL_NTS;
    std::wstring query = L"SELECT SERVERPROPERTY('InstanceDefaultDataPath')";
    std::unique_ptr<SQLWCHAR[]> qry( new SQLWCHAR[query.length() + 2]  );
    memset( qry.get(), '\0', query.length() + 2 );
    uc_to_str_cpy( qry.get(), query );
    if( !result )
    {
        ret = SQLExecDirect( m_hstmt, qry.get(), SQL_NTS );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, CONN_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLBindCol( m_hstmt, 1, SQL_C_WCHAR, &path, 254, &cbPath );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
    {
        ret = SQLFetch( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
        else
            str_to_uc_cpy( defPath, path );
    }
    if( !result )
    {
        ret = SQLCloseCursor( m_hstmt );
        if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
        {
            GetErrorMessage( errorMsg, STMT_ERROR );
            result = 1;
        }
    }
    if( !result )
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_COMMIT );
    else
        ret = SQLEndTran( SQL_HANDLE_DBC, m_hdbc, SQL_ROLLBACK );
    if( ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO )
    {
        GetErrorMessage( errorMsg, CONN_ERROR );
        result = 1;
    }
    return result;
}

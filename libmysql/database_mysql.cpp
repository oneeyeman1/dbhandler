#ifdef WIN32
#include <windows.h>
#pragma execution_character_set("utf-8")
#endif

#if defined __WXMSW__ && defined __MEMORYLEAKS__
#include <vld.h>
#endif

#include <stdio.h>
#include <string>
#include <tuple>
#include <vector>
#include <map>
#include <memory>
#include <string.h>
#include <locale>
#include <cctype>
#include <codecvt>
#include <sstream>
#include <algorithm>
#include <cwctype>
#include "mysql.h"
#include "database.h"
#include "database_mysql.h"

std::mutex Impl::my_mutex;

MySQLDatabase::MySQLDatabase(const int osId, const std::wstring &desktop) : Database( osId, desktop )
{
    m_db = NULL;
    pimpl.m_type = L"mySQL";
    pimpl.m_subtype = L"";
    m_pimpl = new MySQLImpl;
    connectToDatabase = false;
    m_flags = 0;
}

MySQLDatabase::~MySQLDatabase()
{
    if( m_pimpl )
    {
        std::vector<DatabaseTable *> tableVec = pimpl.m_tables[m_pimpl->m_catalog];
        for( std::vector<DatabaseTable *>::iterator it = tableVec.begin(); it < tableVec.end(); it++ )
        {
            std::vector<TableField *> fields = (*it)->GetFields();
            for( std::vector<TableField *>::iterator it1 = fields.begin(); it1 < fields.end(); it1++ )
            {
                delete (*it1);
                (*it1) = NULL;
            }
            std::map<unsigned long,std::vector<FKField *> > fk_fields = (*it)->GetForeignKeyVector();
            for( std::map<unsigned long, std::vector<FKField *> >::iterator it2 = fk_fields.begin(); it2 != fk_fields.end(); it2++ )
            {
                for( std::vector<FKField *>::iterator it3 = (*it2).second.begin(); it3 < (*it2).second.end(); it3++ )
                {
                    delete (*it3);
                    (*it3) = NULL;
                }
            }
            delete (*it);
            (*it) = NULL;
        }
    }
    delete m_pimpl;
    m_pimpl = NULL;
}

int MySQLDatabase::CreateDatabase(const std::wstring &name, const std::unique_ptr<CreateDBOptions> &opts, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    result = Disconnect( errorMsg );
    std::wstring query = L"CREATE DATABASE ";
    if( opts->m_exist )
        query += L"IF NOT EXISTS ";
    query += name;
    auto options = dynamic_cast<MySQLCreateDBOptions *>( opts.get() );
    if( options->m_charSet != L"Default" )
    {
        query += L" CHARACTER SET = " + options->m_charSet;
        query += L" COLLATE = " + options->m_collation;
    }
    if( options->m_encrypted )
        query += L" ENCRYPTION = 'Y'";
    if( !result )
    {
        result = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
        if( result )
        {
            result = 1;
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
        }
        else
        {
            result = mysql_select_db( m_db, m_pimpl->m_myconv.to_bytes( name.c_str() ).c_str() );
            if( result )
            {
                result = 1;
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
            }
        }
    }
    else
        result = 1;
    return result;
}

int MySQLDatabase::DropDatabase(const std::wstring &name, std::vector<std::wstring> &errorMsg)
{
    int result = 0, res;
    std::wstring query = L"DROP DATABASE " + name;
    std::wstring query1 = L"SET FOREIGN_KEY_CHECKS = 0";
    result = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str() );
    if( !result )
    {
        res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
        if( res )
        {
            result = 1;
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
        }
    }
    else
    {
        result = 1;
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
    }
    return result;
}

int MySQLDatabase::Connect(const std::wstring &selectedDSN, std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring err;
    std::wstring errorMessage;
    m_db = mysql_init( m_db );
    if( !m_db )
    {
        err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        errorMsg.push_back( L"Connection to database failed!" );
        result = 1;
    }
    else
    {
        unsigned long max_packet = 536870912;
        mysql_options( m_db, MYSQL_OPT_MAX_ALLOWED_PACKET, &max_packet );
        if( TokenizeConnectionString( selectedDSN, errorMsg ) )
        {
            err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            errorMsg.push_back( L"Connection to database failed!" );
            result = 1;
        }
        else
        {
            m_db = mysql_real_connect( m_db, m_pimpl->m_myconv.to_bytes( m_pimpl->m_host.c_str() ).c_str(), m_pimpl->m_myconv.to_bytes( m_pimpl->m_user.c_str() ).c_str(), m_pimpl->m_myconv.to_bytes( m_pimpl->m_password.c_str() ).c_str(), m_pimpl->m_myconv.to_bytes( m_pimpl->m_dbName.c_str() ).c_str(), m_port, m_pimpl->m_socket == L"" ? NULL : m_pimpl->m_myconv.to_bytes( m_pimpl->m_socket.c_str() ).c_str(), m_flags );
            if( !m_db )
            {
                err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                errorMsg.push_back( L"Connection to database failed!" );
                result = 1;
            }
            else
            {
                GetServerVersion( errorMsg );
                if( !result )
                {
                    if( !connectToDatabase )
                    {
                        if( ServerConnect( dbList, errorMsg ) )
                        {
                            err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                            errorMsg.push_back( err );
                            errorMsg.push_back( L"Connection to database failed!" );
                            result = 1;
                        }
                    }
                    else
                    {
                        pimpl.m_dbName = m_pimpl->m_dbName;
                        if( CreateSystemObjectsAndGetDatabaseInfo( errorMsg ) )
                        {
                            result = 1;
                        }
                        else
                        {
                            m_isConnected = true;
                        }
                    }
                }
            }
        }
    }
    return result;
}

int MySQLDatabase::CreateSystemObjectsAndGetDatabaseInfo(std::vector<std::wstring> &errorMsg)
{
    int result = 0, res;
    MYSQL_STMT *res_stmt;
    std::wstring err;
    std::vector<std::wstring> queries1, queries2, queries3;
    queries1.push_back( L"CREATE TABLE IF NOT EXISTS abcatcol(abc_tnam char(129) NOT NULL, abc_tid integer, abc_ownr char(129) NOT NULL, abc_cnam char(129) NOT NULL, abc_cid smallint, abc_labl char(254), abc_lpos smallint, abc_hdr char(254), abc_hpos smallint, abc_itfy smallint, abc_mask char(31), abc_case smallint, abc_hght smallint, abc_wdth smallint, abc_ptrn char(31), abc_bmap char(1), abc_init char(254), abc_cmnt char(254), abc_edit char(31), abc_tag char(254));" );
    queries1.push_back( L"CREATE TABLE IF NOT EXISTS abcatedt(abe_name char(30) NOT NULL, abe_edit char(254), abe_type smallint, abe_cntr integer, abe_seqn smallint NOT NULL, abe_flag integer, abe_work char(32));" );
    queries1.push_back( L"CREATE TABLE IF NOT EXISTS abcatfmt(abf_name char(30) NOT NULL, abf_frmt char(254), abf_type smallint, abf_cntr integer);" );
    queries1.push_back( L"CREATE TABLE IF NOT EXISTS abcattbl(abt_os integer, abt_tnam char(129) NOT NULL, abt_tid integer, abt_ownr char(129) NOT NULL, abd_fhgt smallint, abd_fwgt smallint, abd_fitl char(1), abd_funl integer, abd_fstr integer, abd_fchr smallint, abd_fptc smallint, abd_ffce char(18), abh_fhgt smallint, abh_fwgt smallint, abh_fitl char(1), abh_funl integer, abh_fstr integer, abh_fchr smallint, abh_fptc smallint, abh_ffce char(18), abl_fhgt smallint, abl_fwgt smallint, abl_fitl char(1), abl_funl integer, abl_fstr integer, abl_fchr smallint, abl_fptc smallint, abl_ffce char(18), abt_cmnt char(254));" );
    queries1.push_back( L"CREATE TABLE IF NOT EXISTS abcatvld(abv_name char(30) NOT NULL, abv_vald char(254), abv_type smallint, abv_cntr integer, abv_msg char(254));" );
    queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name=\'abcatc_x\' AND table_name=\'abcatcol\';" );
    queries2.push_back( L"CREATE UNIQUE INDEX abcatc_x ON abcatcol(abc_tnam ASC, abc_ownr ASC, abc_cnam ASC);" );
    queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name=\'abcate_x\' AND table_name=\'abcatedt\';" );
    queries2.push_back( L"CREATE UNIQUE INDEX abcate_x ON abcatedt(abe_name ASC, abe_seqn ASC);" );
    queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name=\'abcatf_x\' AND table_name=\'abcatfmt\';" );
    queries2.push_back( L"CREATE UNIQUE INDEX abcatf_x ON abcatfmt(abf_name ASC);" );
    queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name=\'abcatt_x\' AND table_name=\'abcattbl\';" );
    queries2.push_back( L"CREATE UNIQUE INDEX abcatt_x ON abcattbl(abt_os ASC, abt_tnam ASC, abt_ownr ASC);" );
    queries2.push_back( L"SELECT 1 FROM information_schema.statistics WHERE index_name=\'abcatv_x\' AND table_name=\'abcatvld\'" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'(General)\', \'(General)\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'0\', \'0\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'0.00\', \'0.00\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'#.##0\', \'#.##0\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'#.##0,00\', \'#.##0,00\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'$#.##0;[$#.##0]\', \'$#.##0;[$#.##0]\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'$#.##0;|RED|[$#.##0]\', \'$#.##0;|RED|[$#.##0]\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'$#.##0,00;[$#.##0,00]\', \'$#.##0,00;[$#.##0,00]\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'$#.##0,00;|RED|[$#.##0,00]\', \'$#.##0,00;|RED|[$#.##0,00]\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'0%\', \'0%\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'0.00%\', \'0.00%\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'0.00E+00\', \'0.00E+00\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'m/d/yy\', \'m/d/yy\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'d-mmm-yy\', \'d-mmm-yy\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'d-mmm\', \'d-mmm\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'mmm-yy\', \'mmm-yy\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'h:mm AM/PM\', \'h:mm AM/PM\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'h:mm:ss AM/PM\', \'h:mm:ss AM/PM\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'h:mm:ss\', \'h:mm:ss\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'Phone_format\', \'(@@@)) @@@-@@@@\', 80, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'m-d-yy\', \'m-d-yy\', 84, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'soc_sec_number\', \'@@@-@@-@@@@\', 80, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'mm/dd/yyyy\', \'mm/dd/yyyy\', 82, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'salary\', \'$###,##0.00\', 81, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatfmt VALUES( \'mm-dd-yyyy\', \'mm-dd-yyyy\', 82, 0 );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( \'Multiple_of_100\', \'CHECK( mod( @column, 100 ) = 0 )\', 81, 3, \'The department number must be \');" );
    queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( \'Positive_number\', \'CHECK( @column > 0 )\', 81, 6, \'Sorry! The value must be greater than 0\');");
    queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( \'Y_or_N\', \'CHECK( @column IN ( \"Y\", \"y\", \"N\", \"n\" )\', 81, 6, \'\');");
    queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( \'must_be_number\', \'CHECK( isNumer( @column )\', 80, 0, \'\');");
    queries3.push_back( L"INSERT IGNORE INTO abcatvld VALUES( \'valid status\', \'CHECK( @status == \"ALT\" )\', 80, 3, \'\');");
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'###-##-####\', \'###-##-####\', 90, 1, 1, 32, \'00\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'###,###.00\', \'###,###.00\', 90, 1, 1, 32, \'10\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'#####\', \'#####\', 90, 1, 1, 32, \'10\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'BenefitsCheckBox\', NULL, 85, 4, 1, 536870916, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'BenefitsCheckBox\', \'Y\', 85, 4, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'BenefitsCheckBox\', \'N\', 85, 4, 3, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'0\', 87, 3, 1, -201326590, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'White\', 87, 3, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'White\', 87, 3, 3, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Black\', 87, 3, 4, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Black\', 87, 3, 5, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Purple\', 87, 3, 6, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Purple\', 87, 3, 7, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Orange\', 87, 3, 8, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Orange\', 87, 3, 9, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Green\', 87, 3, 10, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Green\', 87, 3, 11, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Blue\', 87, 3, 12, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Blue\', 87, 3, 13, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Yellow\', 87, 3, 14, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Yrllow\', 87, 3, 15, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Red\', 87, 3, 16, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Color List\', \'Red\', 87, 3, 17, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Customers\', \'d_dddw_cust\', 88, 2, 1, 536870928, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Customers\', \'id\', 88, 2, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Customers\', \'id\', 88, 2, 3, 0, \'400\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Day Care\', \'Day Care\', 85, 4, 1, 536870916, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Day Care\', \'Y\', 85, 4, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Day Care\', \'N\', 85, 4, 3, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MM/YY\', \'DD/MM/YY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MM/YY HH:MM:SS\', \'DD/MM/YY HH:MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MM/YY HH:MM:SS:FFFFFF\', \'DD/MM/YY HH:MM:SS:FFFFFF\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MM/YYYY\', \'DD/MM/YYYY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MM/YYYY HH:MM:SS\', \'DD/MM/YY HH::MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MMM/YY\', \'DD/MMM/YY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DD/MMM/YY HH:MM:SS\', \'DD/MMM/YY HH:MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DDD/YY\', \'DDD/YY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DDD/YY HH:MM:SS\', \'DDD/YY HH:MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DDD/YYYY\', \'DDD/YYYY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'DDD/YYYY HH:MM:SS\', \'DDD/YYYY HH:MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Department List\', \'d_dddw_dept\', 88, 10, 1, 536870928, \'0\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Department List\', \'dept_id\', 88, 10, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Department List\', \'dept_d\', 88, 10, 3, 0, \'300\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Dollars with cents\', \'$###,###,###.00\', 90, 2, 1, 32, \'00\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'1\', 86, 3, 1, 1073741832, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'Active\', 86, 3, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'A\', 86, 3, 3, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'Terminated\', 86, 3, 4, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'T\', 86, 3, 5, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'On Leave\', 86, 3, 6, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Employee Status\', \'L\', 86, 3, 7, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'employees\', \'d_dddw_sales_reps\', 88, 3, 1, 536870928, \'0\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'employees\', \'emp_id\', 88, 3, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'employees\', \'emp_id\', 88, 3, 3, 0, \'400\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Financial Codes\', \'d_dddw_fin_code\', 88, 3, 1, 536870928, \'0\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Financial Codes\', \'code\', 88, 3, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Financial Codes\', \'code\', 88, 3, 3, 0, \'700\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Health Insurance\', \'health insurance\', 85, 3, 1, 536870928, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Health Insurance\', \'Y\', 85, 3, 2, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'Health Insurance\', \'N\', 85, 3, 3, 0, NULL );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS:FFF\', \'HH:MM:SS:FFF\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS:FFFFFF\', \'HH:MM:SS:FFFFFF\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'JJJ/YY\', \'JJJ/YY\', 90, 1, 1, 32, \'20\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'JJJ/YY HH:MM:SS\', \'JJJ/YY HH:MM:SS\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'JJJ/YYYY\', \'JJJ/YYYY\', 90, 1, 1, 32, \'40\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    queries3.push_back( L"INSERT IGNORE INTO abcatedt VALUES( \'HH:MM:SS\', \'HH:MM:SS\', 90, 1, 1, 32, \'30\' );" );
    std::wstring query8 = L"SELECT USER()";
    std::wstring query = L"SELECT 1 FROM information_schema.statistics WHERE table_name = ? AND index_name = ?;";
    res_stmt = mysql_stmt_init( m_db );
    if( !res_stmt )
    {
        err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res_stmt ) );
        errorMsg.push_back( err );
    }
    res = mysql_query( m_db, "START TRANSACTION" );
    if( res )
    {
        err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        errorMsg.push_back( L"Connection to database failed!" );
        result = 1;
    }
    else
    {
        for( std::vector<std::wstring>::iterator it = queries1.begin(); it < queries1.end(); ++it )
        {
            res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( (*it).c_str() ).c_str() );
            if( res )
            {
                err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                errorMsg.push_back( L"Connection to database failed!" );
                result = 1;
                break;
            }
        }
        if( !result )
        {
            auto i = 1;
            auto create = false;
            for( std::vector<std::wstring>::iterator it1 = queries2.begin(); it1 < queries2.end(); ++it1, ++i )
            {
                if( i % 2 == 0 )
                {
                    if( create )
                    {
                        res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( (*it1).c_str() ).c_str() );
                        if( res )
                        {
                            err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                            errorMsg.push_back( err );
                            errorMsg.push_back( L"Connection to database failed!" );
                            result = 1;
                            break;
                        }
                    }
                    create = false;
                }
                else
                {
                    MYSQL_RES *resultset;
                    res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( (*it1).c_str() ).c_str() );
                    if( res )
                    {
                        err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                        errorMsg.push_back( err );
                        errorMsg.push_back( L"Connection to database failed!" );
                        result = 1;
                        break;
                    }
                    resultset = mysql_store_result( m_db );
                    if( !resultset && mysql_errno( m_db ) != 0 )
                    {
                        err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                        errorMsg.push_back( err );
                        errorMsg.push_back( L"Connection to database failed!" );
                        result = 1;
                        break;
                    }
                    else if( resultset )
                    {
                        auto count = mysql_num_rows( resultset );
                        if( !count )
                            create = true;
                    }
                    mysql_free_result( resultset );
                }
            }
        }
        if( !result )
        {
            for( std::vector<std::wstring>::iterator it = queries3.begin(); it < queries3.end(); ++it )
            {
                res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( (*it).c_str() ).c_str() );
                if( res )
                {
                    err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                    errorMsg.push_back( L"Connection to database failed!" );
                    result = 1;
                    break;
                }
            }
        }
        if( !result )
        {
            res = mysql_commit( m_db );
            if( res )
            {
                err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                errorMsg.push_back( L"Connection to database failed!" );
                result = 1;
            }
        }
        else
        {
            res = mysql_rollback( m_db );
            if( res )
            {
                err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                errorMsg.push_back( L"Connection to database failed!" );
                result = 1;
            }
        }
        if( mysql_stmt_close( res_stmt ) )
        {
            err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res_stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !res || errorMsg.empty() )
    {
        result = GetTableListFromDb( errorMsg );
        if( !result )
        {
            res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query8.c_str() ).c_str() );
            if( !res )
            {
                MYSQL_RES *results = mysql_store_result( m_db );
                if( !results )
                {
                    err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                    result = 1;
                }
                else
                {
                    MYSQL_ROW row;
                    while( ( row = mysql_fetch_row( results ) ) != NULL )
                    {
                        pimpl.m_connectedUser = m_pimpl->m_myconv.from_bytes( row[0] );
                    }
                }
                mysql_free_result( results );
            }
            else
            {
                err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
    }
    return result;
}

int MySQLDatabase::ServerConnect(std::vector<std::wstring> &dbList, std::vector<std::wstring> &errorMsg)
{
    std::wstring err;
    int result = 0, res;
    std::wstring query = L"SELECT schema_name FROM information_schema.schemata";
    res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
    if( !res )
    {
        err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    else
    {
        MYSQL_RES *res1 = mysql_store_result(m_db);
        if( !res1 )
        {
            err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
        else
        {
            MYSQL_ROW row;
            while( ( row = mysql_fetch_row( res1 ) ) != NULL )
            {
                dbList.push_back( m_pimpl->m_myconv.from_bytes( row[0] ) );
            }
        }
    }
    return result;
}

int MySQLDatabase::Disconnect(std::vector<std::wstring> &UNUSED(errorMsg))
{
    int result = 0;
    if( !m_isConnected )
        return 0;
    mysql_close( m_db );
    m_db = NULL;
    for( std::map<std::wstring, std::vector<DatabaseTable *> >::iterator it = pimpl.m_tables.begin(); it != pimpl.m_tables.end(); it++ )
    {
        std::vector<DatabaseTable *> tableVec = (*it).second;
        for( std::vector<DatabaseTable *>::iterator it1 = tableVec.begin(); it1 < tableVec.end(); it1++ )
        {
            delete (*it1);
            (*it1) = NULL;
        }
    }
    delete m_pimpl;
    m_pimpl = NULL;
    return result;
}

int MySQLDatabase::GetTableListFromDb(std::vector<std::wstring> &errorMsg)
{
    short osid = 0;
    MYSQL_STMT *stmt1, *stmt2;
    int res, result = 0, count = 0;
    std::wstring errorMessage;
    std::wstring query1 = L"SELECT t.table_catalog, t.table_schema, t.table_name, \"\" AS owner, CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t;";
    std::wstring query2;
    MYSQL_BIND params[6];
    MYSQL_RES *results = nullptr;
    const char *names[6] = { "OS", "fullname", "schema", "table", "table", "schema" };
    long unsigned int len[5];
#if MYSQL_VERSION_ID > 80001
    bool is_null[6] = {false, false, false, false, false, false};
#else
    char is_null[6];
#endif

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
    if( pimpl.m_versionMajor >= 8 && pimpl.m_versionMinor >= 0 )
    {
        if( osid == WINDOWS )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', \'\' );";
        else if( osid == GTK )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', \'\' );";
        else if( osid == QT )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', \'\' );";
        else if( osid == OSX )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE name = CONCAT(?,'/', ?) ) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', \'\' );";
    }
    else
    {
        if( osid == WINDOWS )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 1, 0, \'MS Sans Serif\', \'\' );";
        else if( osid == GTK )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Serif\', \'\' );";
        else if( osid == QT )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', 8, 400, \'N\', \'N\', 0, 34, 0, \'Cantrell\', \'\' );";
        else if( osid == OSX )
            query2 = L"INSERT IGNORE INTO abcattbl VALUES( ?, ?, (SELECT CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_SYS_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_name = ? AND t.table_schema = ?), \'\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', 8, 400, \'N\', \'N\', 0, 34, 0, \'MS Sans Serif\', \'\' );";
    }
    res = mysql_query( m_db, "BEGIN" );
    if( res )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str() );
        if( res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        results = mysql_store_result( m_db );
        if( !results )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_ROW row;
        MYSQL_STMT *stmt = mysql_stmt_init( m_db );
        if( !stmt )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
        if( !result )
        {
            if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query2.c_str() ).c_str(), query2.length() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            memset( params, 0, sizeof( params ) );
            params[0].buffer_type = MYSQL_TYPE_LONG;
            params[0].buffer = &osid;
            params[0].is_null = &is_null[0];
            params[0].is_unsigned = true;
            params[0].length = 0;
            while( ( row = mysql_fetch_row( results ) ) != NULL )
            {
                char *catalog_name = row[0] ? row[0] : NULL;
                char *schema_name = row[1] ? row[1] : NULL;
                char *table_name = row[2] ? row[2] : NULL;
                pimpl.m_tableDefinitions[m_pimpl->m_myconv.from_bytes( catalog_name )].push_back( TableDefinition( m_pimpl->m_myconv.from_bytes( catalog_name ), m_pimpl->m_myconv.from_bytes( schema_name ), m_pimpl->m_myconv.from_bytes( table_name ) ) );
                count++;
                len[0] = strlen( schema_name ) + strlen( table_name ) + 2;
                len[1] = strlen( schema_name );
                len[2] = strlen( table_name );
                std::unique_ptr<char[]> fullName( new char[len[0]] );
                memset( fullName.get(), '\0', len[0] );
                snprintf( fullName.get(), len[0], "%s/%s", schema_name, table_name );
                params[1].buffer_type = MYSQL_TYPE_STRING;
                params[1].buffer = fullName.get();
                params[1].buffer_length = 130;
                params[1].is_null = &is_null[1];
                params[1].length = &len[0];
                params[2].buffer_type = MYSQL_TYPE_STRING;
                params[2].buffer = schema_name;
                params[2].buffer_length = 64;
                params[2].is_null = &is_null[2];
                params[2].length = &len[1];
                params[3].buffer_type = MYSQL_TYPE_STRING;
                params[3].buffer = table_name;
                params[3].buffer_length = 64;
                params[3].is_null = &is_null[3];
                params[3].length = &len[2];
                params[4].buffer_type = MYSQL_TYPE_STRING;
                params[4].buffer = table_name;
                params[4].buffer_length = 64;
                params[4].is_null = &is_null[4];
                params[4].length = &len[2];
                params[5].buffer_type = MYSQL_TYPE_STRING;
                params[5].buffer = schema_name;
                params[5].buffer_length = 64;
                params[5].is_null = &is_null[5];
                params[5].length = &len[1];
#if MYSQL_VERSION_ID < 84000
                if( mysql_stmt_bind_param( stmt, params ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                    errorMsg.push_back( err );
                    result = 1;
                    break;
                }
#else
                if( mysql_stmt_bind_named_param( stmt, params, 6, names ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                    errorMsg.push_back( err );
                    result = 1;
                    break;
                }
#endif
                if( mysql_stmt_execute( stmt ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                    errorMsg.push_back( err );
                    result = 1;
                    break;
                }
            }
            if( !result )
            {
                if( mysql_stmt_close( stmt ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                    result = 1;
                }
            }
        }
    }
    if( !result )
    {
        if( mysql_query( m_db, "COMMIT" ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    else
    {
        if( mysql_query( m_db, "ROLLBACK" ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    mysql_free_result( results );
    return result;
}

int MySQLDatabase::CreateIndex(const std::wstring &command, const std::wstring &index_name, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    bool exists = IsIndexExists( index_name, catalogName, schemaName, tableName, errorMsg );
    if( exists )
    {
        std::wstring temp1 = L"Index ";
        temp1 += index_name;
        temp1 += L" already exists.";
        errorMsg.push_back( temp1 );
        result = 1;
    }
    else
    {
        int res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( command.c_str() ).c_str() );
        if( res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

int MySQLDatabase::DropIndex(const std::wstring &fullTableName, const std::wstring &indexName, const DropIndexOption &options, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query = L"DROP INDEX " + indexName + L" ON " + fullTableName;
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
    int res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
    if( res )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    return result;
}

bool MySQLDatabase::IsSystemIndexExists(MYSQL_STMT *res, const std::wstring &indexName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    bool exists = false;
    char *str_data[2] = { NULL, NULL };
    unsigned long *str_length[3];
    MYSQL_BIND values[2];
    memset( values, 0, sizeof( values ) );
    str_data[0] = new char[tableName.length() + 1];
    str_data[1] = new char[indexName.length() + 1];
    memset( str_data[0], 0, tableName.length() + 1 );
    memset( str_data[1], 0, indexName.length() + 1 );
    str_length[0] = new unsigned long;
    str_length[1] = new unsigned long;
    values[0].buffer_type = MYSQL_TYPE_STRING;
    values[1].buffer_type = MYSQL_TYPE_STRING;
    values[0].buffer = str_data[0];
    values[1].buffer = str_data[1];
    values[0].buffer_length = tableName.length();
    values[1].buffer_length = indexName.length();
    values[0].is_null = 0;
    values[1].is_null = 0;
    values[0].length = str_length[0];
    values[1].length = str_length[1];
    strncpy( str_data[0], m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str(), tableName.length() );
    strncpy( str_data[1], m_pimpl->m_myconv.to_bytes( indexName.c_str() ).c_str(), indexName.length() );
    *str_length[0] = tableName.length();
    *str_length[1] = indexName.length();
    if( mysql_stmt_bind_param( res, values ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
        errorMsg.push_back( err );
    }
    else
    {
        if( mysql_stmt_execute( res ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
            errorMsg.push_back( err );
        }
        else
        {
            if( mysql_stmt_fetch( res ) != MYSQL_NO_DATA )
                exists = 1;
        }
    }
    if( mysql_stmt_free_result( res ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
    }
    if( mysql_stmt_reset( res ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
    }
    delete str_data[0];
    str_data[0] = NULL;
    delete str_data[1];
    str_data[1] = NULL;
    delete str_length[0];
    str_length[0] = NULL;
    delete str_length[1];
    str_length[1] = NULL;
    return exists;
}

bool MySQLDatabase::IsIndexExists(const std::wstring &indexName, const std::wstring &catalogName, const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    MYSQL_STMT *res;
    bool exists = false;
    char *str_data[3];
    unsigned long *str_length[3];
    std::wstring query = L"SELECT 1 FROM information_schema.statistics WHERE table_schema = ? AND table_name = ? AND index_name = ? AND table_catalog = ?";
    res = mysql_stmt_init( m_db );
    if( !res )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
    }
    else
    {
        if( mysql_stmt_prepare( res, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
            errorMsg.push_back( err );
        }
        else
        {
            MYSQL_BIND values[4];
            memset( values, 0, sizeof( values ) );
            str_data[0] = new char[schemaName.length()];
            str_data[1] = new char[tableName.length()];
            str_data[2] = new char[indexName.length()];
            str_data[3] = new char[catalogName.length()];
            str_length[0] = new unsigned long;
            str_length[1] = new unsigned long;
            str_length[2] = new unsigned long;
            str_length[3] = new unsigned long;
            values[0].buffer_type = MYSQL_TYPE_STRING;
            values[1].buffer_type = MYSQL_TYPE_STRING;
            values[2].buffer_type = MYSQL_TYPE_STRING;
            values[3].buffer_type = MYSQL_TYPE_STRING;
            values[0].buffer = str_data[0];
            values[1].buffer = str_data[1];
            values[2].buffer = str_data[2];
            values[3].buffer = str_data[3];
            values[0].buffer_length = schemaName.length();
            values[1].buffer_length = tableName.length();
            values[2].buffer_length = indexName.length();
            values[3].buffer_length = catalogName.length();
            values[0].is_null = 0;
            values[1].is_null = 0;
            values[2].is_null = 0;
            values[3].is_null = 0;
            values[0].length = str_length[0];
            values[1].length = str_length[1];
            values[2].length = str_length[2];
            values[3].length = str_length[3];
            strncpy( str_data[0], m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str(), schemaName.length() );
            strncpy( str_data[1], m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str(), tableName.length() );
            strncpy( str_data[2], m_pimpl->m_myconv.to_bytes( indexName.c_str() ).c_str(), indexName.length() );
            strncpy( str_data[3], m_pimpl->m_myconv.to_bytes( catalogName.c_str() ).c_str(), catalogName.length() );
            *str_length[0] = schemaName.length();
            *str_length[1] = tableName.length();
            *str_length[2] = indexName.length();
            *str_length[3] = catalogName.length();
            if( mysql_stmt_bind_param( res, values ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
                errorMsg.push_back( err );
            }
            else
            {
                if( mysql_stmt_execute( res ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
                    errorMsg.push_back( err );
                }
                else
                {
                    auto result = mysql_stmt_fetch( res );
                    if( !result )
                        exists = 1;
                    else if( result != MYSQL_NO_DATA )
                    {
                        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res ) );
                        errorMsg.push_back( err );
                    }
                }
            }
        }
        if( mysql_stmt_close( res ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
        }
    }
    delete str_data[0];
    str_data[0] = NULL;
    delete str_data[1];
    str_data[1] = NULL;
    delete str_data[2];
    str_data[2] = NULL;
    delete str_length[0];
    str_length[0] = NULL;
    delete str_length[1];
    str_length[1] = NULL;
    delete str_length[2];
    str_length[2] = NULL;
    return exists;
}

int MySQLDatabase::GetTableProperties(DatabaseTable *table, std::vector<std::wstring> &errorMsg)
{
    MYSQL_STMT *stmt = NULL;
    int result = 0, id;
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
    char *str_data1 = nullptr, *str_data2 = nullptr, *str_data3 = nullptr, tName[129], owner[129], datafontname[18], headingfontname[18], labelfontname[18], comments[254];
    int tableId;
    short int datafontheight, datafontweight, datafontset, datafontptc, headingfontheight, headingfontweight, headingfontset, headingfontptc, labelfontheight, labelfontweight, labelfontset, labelfontptc;
    short int datafontunderline, headingfontunderline, labelfontunderline, datafontstriken, headingfontstriken, labelfontstriken;
    char datafontitalic = 'N', headingfontitalic = 'N', labelfontitalic = 'N';
    std::wstring query = L"SELECT rtrim(abt_tnam), abt_tid, rtrim(abt_ownr), abd_fhgt, abd_fwgt, abd_fitl, abd_funl, abd_fstr, abd_fchr, abd_fptc, rtrim(abd_ffce), abh_fhgt, abh_fwgt, abh_fitl, abh_funl, abh_fstr, abh_fchr, abh_fptc, rtrim(abh_ffce), abl_fhgt, abl_fwgt, abl_fitl, abl_funl, abl_fstr, abl_fchr, abl_fptc, rtrim(abl_ffce), rtrim(abt_cmnt) FROM abcattbl WHERE abt_ownr = ? AND abt_tnam = ? AND abt_os = ?;";
    std::wstring schemaName = table->GetSchemaName(), tableName = table->GetTableName(), ownerName = table->GetTableOwner();
    stmt = mysql_stmt_init( m_db );
    if( !stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
        errorMsg.push_back( err );
        result = 1;
    }
    else
    {
        int res = mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() );
        if( res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
        else
        {
            MYSQL_BIND params[3];
            unsigned long str_length1, str_length2;
            str_data3 = new char[ownerName.length()];
            str_data2 = new char[tableName.length() + schemaName.length() + 1];
            memset( params, 0, sizeof( params ) );
            params[0].buffer_type = MYSQL_TYPE_STRING;
            params[0].buffer = (char *) str_data3;
            params[0].buffer_length = ownerName.length();
            params[0].is_null = 0;
            params[0].length = &str_length1;
            params[1].buffer_type = MYSQL_TYPE_STRING;
            params[1].buffer = (char *) str_data2;
            params[1].buffer_length = tableName.length() + schemaName.length() + 1;
            params[1].is_null = 0;
            params[1].length = &str_length2;
            params[3].buffer_type = MYSQL_TYPE_LONG;
            params[3].buffer = (char  *) &id;
            params[3].is_null = 0;
            params[3].length = 0;
            res = mysql_stmt_bind_param( stmt, params );
            if( res )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                errorMsg.push_back( err );
                result = 1;
            }
            else
            {
                strncpy( str_data2, m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str(), schemaName.length() );
                strncpy( str_data2, "/", 1 );
                strncpy( str_data2, m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str(), schemaName.length() );
                str_length1 = schemaName.length();
                str_length2 = tableName.length();
                res = mysql_stmt_execute( stmt );
                if( res )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                    errorMsg.push_back( err );
                    result = 1;
                }
                else
                {
                    MYSQL_BIND results[28];
#if MYSQL_VERSION_ID > 80001
                    bool is_null[28], error[28];
#else
                    char is_null[28], error[28];
#endif
                    unsigned long length[28];
                    memset( results, 0, sizeof( results ) );
                    results[0].buffer_type = MYSQL_TYPE_STRING;
                    results[0].buffer = (char *)tName;
                    results[0].buffer_length = 129;
                    results[0].is_null = &is_null[0];
                    results[0].length = &length[0];
                    results[0].error = &error[0];
                    results[1].buffer_type = MYSQL_TYPE_LONG;
                    results[1].buffer = (char *) &tableId;
                    results[1].is_null = &is_null[1];
                    results[1].length = &length[1];
                    results[1].error = &error[1];
                    results[2].buffer_type = MYSQL_TYPE_STRING;
                    results[2].buffer = (char *)owner;
                    results[2].buffer_length = 129;
                    results[2].is_null = &is_null[2];
                    results[2].length = &length[2];
                    results[2].error = &error[2];
                    results[3].buffer_type = MYSQL_TYPE_SHORT;
                    results[3].buffer = (char *) &datafontheight;
                    results[3].is_null = &is_null[3];
                    results[3].length = &length[3];
                    results[3].error = &error[3];
                    results[4].buffer_type = MYSQL_TYPE_SHORT;
                    results[4].buffer = (char *) &datafontweight;
                    results[4].is_null = &is_null[4];
                    results[4].length = &length[4];
                    results[4].error = &error[4];
                    results[5].buffer_type = MYSQL_TYPE_STRING;
                    results[5].buffer = (char *)&datafontitalic;
                    results[5].buffer_length = 1;
                    results[5].is_null = &is_null[5];
                    results[5].length = &length[5];
                    results[5].error = &error[5];
                    results[6].buffer_type = MYSQL_TYPE_SHORT;
                    results[6].buffer = (char *)&datafontunderline;
                    results[6].is_null = &is_null[6];
                    results[6].length = &length[6];
                    results[6].error = &error[6];
                    results[7].buffer_type = MYSQL_TYPE_SHORT;
                    results[7].buffer = (char *)&datafontstriken;
                    results[7].is_null = &is_null[7];
                    results[7].length = &length[7];
                    results[7].error = &error[7];
                    results[8].buffer_type = MYSQL_TYPE_SHORT;
                    results[8].buffer = (char *) &datafontset;
                    results[8].is_null = &is_null[8];
                    results[8].length = &length[8];
                    results[8].error = &error[8];
                    results[9].buffer_type = MYSQL_TYPE_SHORT;
                    results[9].buffer = (char *) &datafontptc;
                    results[9].is_null = &is_null[9];
                    results[9].length = &length[9];
                    results[9].error = &error[9];
                    results[10].buffer_type = MYSQL_TYPE_STRING;
                    results[10].buffer = (char *)datafontname;
                    results[10].buffer_length = 18;
                    results[10].is_null = &is_null[10];
                    results[10].length = &length[10];
                    results[10].error = &error[10];
                    results[11].buffer_type = MYSQL_TYPE_SHORT;
                    results[11].buffer = (char *) &headingfontheight;
                    results[11].is_null = &is_null[11];
                    results[11].length = &length[11];
                    results[11].error = &error[11];
                    results[12].buffer_type = MYSQL_TYPE_SHORT;
                    results[12].buffer = (char *) &headingfontweight;
                    results[12].is_null = &is_null[12];
                    results[12].length = &length[12];
                    results[12].error = &error[12];
                    results[13].buffer_type = MYSQL_TYPE_STRING;
                    results[13].buffer = (char *)&headingfontitalic;
                    results[13].buffer_length = 1;
                    results[13].is_null = &is_null[13];
                    results[13].length = &length[13];
                    results[13].error = &error[13];
                    results[14].buffer_type = MYSQL_TYPE_SHORT;
                    results[14].buffer = (char *)&headingfontunderline;
                    results[14].is_null = &is_null[14];
                    results[14].length = &length[14];
                    results[14].error = &error[14];
                    results[15].buffer_type = MYSQL_TYPE_SHORT;
                    results[15].buffer = (char *)&headingfontstriken;
                    results[15].is_null = &is_null[15];
                    results[15].length = &length[15];
                    results[15].error = &error[15];
                    results[16].buffer_type = MYSQL_TYPE_SHORT;
                    results[16].buffer = (char *) &headingfontset;
                    results[16].is_null = &is_null[16];
                    results[16].length = &length[16];
                    results[16].error = &error[16];
                    results[17].buffer_type = MYSQL_TYPE_SHORT;
                    results[17].buffer = (char *) &headingfontptc;
                    results[17].is_null = &is_null[17];
                    results[17].length = &length[17];
                    results[17].error = &error[17];
                    results[18].buffer_type = MYSQL_TYPE_STRING;
                    results[18].buffer = (char *)headingfontname;
                    results[18].buffer_length = 18;
                    results[18].is_null = &is_null[18];
                    results[18].length = &length[18];
                    results[18].error = &error[18];
                    results[19].buffer_type = MYSQL_TYPE_SHORT;
                    results[19].buffer = (char *) &labelfontheight;
                    results[19].is_null = &is_null[19];
                    results[19].length = &length[19];
                    results[19].error = &error[19];
                    results[20].buffer_type = MYSQL_TYPE_SHORT;
                    results[20].buffer = (char *) &labelfontweight;
                    results[20].is_null = &is_null[20];
                    results[20].length = &length[20];
                    results[20].error = &error[20];
                    results[21].buffer_type = MYSQL_TYPE_STRING;
                    results[21].buffer = (char *)&labelfontitalic;
                    results[21].buffer_length = 1;
                    results[21].is_null = &is_null[21];
                    results[21].length = &length[21];
                    results[21].error = &error[21];
                    results[22].buffer_type = MYSQL_TYPE_SHORT;
                    results[22].buffer = (char *)&labelfontunderline;
                    results[22].is_null = &is_null[22];
                    results[22].length = &length[22];
                    results[22].error = &error[22];
                    results[23].buffer_type = MYSQL_TYPE_SHORT;
                    results[23].buffer = (char *)&labelfontstriken;
                    results[23].is_null = &is_null[23];
                    results[23].length = &length[23];
                    results[23].error = &error[23];
                    results[24].buffer_type = MYSQL_TYPE_SHORT;
                    results[24].buffer = (char *) &labelfontset;
                    results[24].is_null = &is_null[24];
                    results[24].length = &length[24];
                    results[24].error = &error[24];
                    results[25].buffer_type = MYSQL_TYPE_SHORT;
                    results[25].buffer = (char *) &labelfontptc;
                    results[25].is_null = &is_null[25];
                    results[25].length = &length[25];
                    results[25].error = &error[25];
                    results[26].buffer_type = MYSQL_TYPE_STRING;
                    results[26].buffer = (char *)labelfontname;
                    results[26].buffer_length = 18;
                    results[26].is_null = &is_null[26];
                    results[26].length = &length[26];
                    results[26].error = &error[26];
                    results[27].buffer_type = MYSQL_TYPE_STRING;
                    results[27].buffer = (char *)comments;
                    results[27].buffer_length = 254;
                    results[27].is_null = &is_null[27];
                    results[27].length = &length[27];
                    results[27].error = &error[27];
                    if( mysql_stmt_bind_result( stmt, results ) )
                    {
                        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                        errorMsg.push_back( err );
                        result = 1;
                    }
                    else
                    {
                        if( mysql_stmt_store_result( stmt ) )
                        {
                            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
                            errorMsg.push_back( err );
                            result = 1;
                        }
                        else
                        {
                            while( !mysql_stmt_fetch( stmt ) )
                            {
                                TableProperties prop;
                                prop.m_dataFontSize = datafontheight;
                                prop.m_dataFontWeight = datafontweight;
                                prop.m_dataFontItalic = datafontitalic;
                                prop.m_dataFontUnderline = datafontunderline;
                                prop.m_dataFontCharacterSet = datafontset;
                                prop.m_dataFontPixelSize = datafontptc;
                                prop.m_dataFontName = m_pimpl->m_myconv.from_bytes( datafontname );
                                prop.m_headingFontSize = headingfontheight;
                                prop.m_headingFontWeight = headingfontweight;
                                prop.m_headingFontItalic = headingfontitalic;
                                prop.m_headingFontUnderline = headingfontunderline;
                                prop.m_headingFontCharacterSet = headingfontset;
                                prop.m_headingFontPixelSize = headingfontptc;
                                prop.m_headingFontName = m_pimpl->m_myconv.from_bytes( headingfontname );
                                prop.m_labelFontSize = labelfontheight;
                                prop.m_labelFontWeight = labelfontweight;
                                prop.m_labelFontItalic = labelfontitalic;
                                prop.m_labelFontUnderline = labelfontunderline;
                                prop.m_labelFontCharacterSer = labelfontset;
                                prop.m_labelFontPixelSize = labelfontptc;
                                prop.m_labelFontName = m_pimpl->m_myconv.from_bytes( labelfontname );
                                prop.m_comment = m_pimpl->m_myconv.from_bytes( comments );
                                table->SetTableProperties( prop );
                            }
                        }
                    }
                }
            }
        }
    }
    if( stmt )
    {
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    auto prop = table->GetTableProperties();
    table->SetFullName( table->GetCatalog() + L"." + table->GetSchemaName() + L"." + table->GetTableName() );
    table->SetTableProperties( prop );
    delete str_data1;
    delete str_data2;
    str_data1 = NULL;
    str_data2 = NULL;
    return result;
}

int MySQLDatabase::SetTableProperties(const DatabaseTable *table, const TableProperties &properties, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int result = 0, id;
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
    bool exist;
    std::wstring query = L"BEGIN TRANSACTION";
    std::wostringstream istr;
    int res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
    if( res )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    else
    {
        std::wstring tableName = table->GetTableName();
        std::wstring schemaName = table->GetSchemaName();
        std::wstring comment = table->GetTableProperties().m_comment;
        std::wstring owner = table->GetTableOwner();
        unsigned long tableId = table->GetTableId();
        exist = IsTablePropertiesExist( table, errorMsg );
        if( errorMsg.size() != 0 )
            result = 1;
        else
        {
            if( exist )
            {
                command = L"UPDATE `abcattbl` SET `abt_tnam` = \'";
                command += schemaName + L"." + tableName;
                command += L"\', `abt_tid` = ";
                command += std::to_wstring( tableId );
                command += L", `abt_ownr` = \'";
                command += owner;
                command += L"\',  `abd_fhgt` = ";
                command += std::to_wstring( properties.m_dataFontSize );
                command += L", `abd_fwgt` = ";
                command += std::to_wstring( properties.m_dataFontWeight );
                command += L", `abd_fitl` = \'";
                command += properties.m_dataFontItalic ? L"Y" : L"N";
                command += L"\', `abd_funl` = \'";
                command += properties.m_dataFontUnderline ? L"Y" : L"N";
                command += L"\', `abd_fchr` = ";
                command += std::to_wstring( properties.m_dataFontEncoding );
                command += L", `abd_fptc` = ";
                command += std::to_wstring( properties.m_dataFontPixelSize );
                command += L", `abd_ffce` = \'";
                command += properties.m_dataFontName;
                command += L"\', `abh_fhgt` = ";
                command += std::to_wstring( properties.m_headingFontSize );
                command += L", `abd_fwgt` = ";
                command += std::to_wstring( properties.m_headingFontWeight );
                command += L", `abh_fitl` = \'";
                command += properties.m_headingFontItalic ? L"Y" : L"N";
                command += L"\', `abh_funl` = \'";
                command += properties.m_headingFontUnderline ? L"Y" : L"N";
                command += L"\', `abh_fchr` = ";
                command += std::to_wstring( properties.m_headingFontEncoding );
                command += L", `abh_fptc` = ";
                command += std::to_wstring( properties.m_headingFontPixelSize );
                command += L", `abh_ffce` = \'";
                command += properties.m_headingFontName;
                command += L"\', `abl_fhgt` = ";
                command += std::to_wstring( properties.m_labelFontSize );
                command += L", `abl_fwgt` = ";
                command += std::to_wstring( properties.m_labelFontWeight );
                command += L", `abl_fitl` = \'";
                command += properties.m_labelFontItalic ? L"Y" : L"N";
                command += L"\', \"abl_funl\" = \'";
                command += properties.m_labelFontUnderline ? L"Y" : L"N";
                command += L"\', `abl_fchr` = ";
                command += std::to_wstring( properties.m_labelFontEncoding );
                command += L", `abl_fptc` = ";
                command += std::to_wstring( properties.m_labelFontPixelSize );
                command += L", `abl_ffce` = \'";
                command += properties.m_labelFontName;
                command += L"\', `abt_cmnt` = \'";
                command += comment;
                command += L"\' WHERE `abt_tnam` = \'";
                command += schemaName + L"/" + tableName;
                command += L"\' AND `abt_tid` = ";
                command += std::to_wstring( tableId );
                command += L" AND `abt_ownr` = \'";
                command += owner;
                command += L"\';";
            }
            else
            {
                command = L"INSERT INTO `abcattbl` VALUES( ";
                command += std::to_wstring( id );
                command += L", \'" + schemaName + L"/" + tableName;
                command += L"\', ";
                command += std::to_wstring( tableId );
                command += L", \'";
                command += owner;
                command += L"\', ";
                command += std::to_wstring( properties.m_dataFontSize );
                command += L", ";
                command += std::to_wstring( properties.m_dataFontWeight );
                command += L", \'";
                command += properties.m_dataFontItalic ? L"Y" : L"N";
                command += L"\', \'";
                command += properties.m_dataFontUnderline ? L"Y" : L"N";
                command += L"\', ";
                command += std::to_wstring( properties.m_dataFontEncoding );
                command += L", ";
                command += std::to_wstring( properties.m_dataFontPixelSize );
                command += L", \'";
                command += properties.m_dataFontName;
                command += L"\', ";
                command += std::to_wstring( properties.m_headingFontSize );
                command += L", ";
                command += std::to_wstring( properties.m_headingFontWeight );
                command += L", \'";
                command += properties.m_headingFontItalic ? L"Y" : L"N";
                command += L"\', \'";
                command += properties.m_headingFontUnderline ? L"Y" : L"N";
                command += L"\', ";
                command += std::to_wstring( properties.m_headingFontEncoding );
                command += L", ";
                command += std::to_wstring( properties.m_headingFontPixelSize );
                command += L", \'";
                command += properties.m_headingFontName;
                command += L"\', ";
                command += std::to_wstring( properties.m_labelFontSize );
                command += L", ";
                command += std::to_wstring( properties.m_labelFontWeight );
                command += L", \'";
                command += properties.m_labelFontItalic ? L"Y" : L"N";
                command += L"\', \'";
                command += properties.m_labelFontUnderline ? L"Y" : L"N";
                command += L"\', ";
                command += std::to_wstring( properties.m_labelFontEncoding );
                command += L", ";
                command += std::to_wstring( properties.m_labelFontPixelSize );
                command += L", \'";
                command += properties.m_labelFontName;
                command += L"\', \'";
                command += comment;
                command += L"\' );";
            }
            if( !isLog )
            {
                res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( command.c_str() ).c_str() );
                if( res )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                    result = 1;
                }
            }
        }
        if( result == 1 )
            query = L"ROLLBACK";
        else
            query = L"COMMIT";
        res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( command.c_str() ).c_str() );
        if( res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

bool MySQLDatabase::IsTablePropertiesExist(const DatabaseTable *table, std::vector<std::wstring> &errorMsg)
{
    bool result = false;
    char *str_data1 = NULL, *str_data2 = NULL;
    MYSQL_STMT *stmt = NULL;
    std::wstring tname = const_cast<DatabaseTable *>( table )->GetSchemaName() + L".";
    tname += const_cast<DatabaseTable *>( table )->GetTableName();
    std::wstring query = L"SELECT 1 FROM abcattbl WHERE abt_tnam = ? AND abt_ownr = ?;";
    stmt = mysql_stmt_init( m_db );
    if( !stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
    }
    else
    {
        if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
        }
        else
        {
            MYSQL_BIND params[2];
            unsigned long str_length1, str_length2;
            str_data1 = new char[tname.length()], str_data2 = new char[pimpl.m_connectedUser.length()];
            memset( params, 0, sizeof( params ) );
            params[0].buffer_type = MYSQL_TYPE_STRING;
            params[0].buffer = (char *) str_data1;
            params[0].buffer_length = tname.length();
            params[0].is_null = 0;
            params[0].length = &str_length1;
            params[1].buffer_type = MYSQL_TYPE_STRING;
            params[1].buffer = (char *) str_data2;
            params[1].buffer_length = pimpl.m_connectedUser.length();
            params[1].is_null = 0;
            params[1].length = &str_length2;
            if( mysql_stmt_bind_param( stmt, params ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
            }
            else
            {
                if( mysql_stmt_execute( stmt ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                }
                else
                {
                    if( !( mysql_store_result( m_db ) ) )
                    {
                        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                        errorMsg.push_back( err );
                    }
                    else
                    {
                        if( mysql_stmt_num_rows( stmt ) == 1 )
                            result = true;
                    }
                }
            }
        }
    }
    if( stmt )
    {
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
        }
    }
    delete str_data1;
    str_data1 = NULL;
    delete str_data2;
    str_data2 = NULL;
    return result;
}

int MySQLDatabase::GetFieldProperties(const std::wstring &tableName, const std::wstring &schemaName, const std::wstring &ownerName, const std::wstring &fieldName, TableField *field, std::vector<std::wstring> &errorMsg)
{
    unsigned long len[5];
    MYSQL_STMT *stmt = nullptr;
    int result = 0;
    int type;
    char *label, *comment, *heading, *mask;
    int labelAlignment = 0, headingAlignment = 0, justify = 0;
    len[0] = strlen( m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() ) + 1;
    len[1] = strlen( m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str() ) + 1;
    len[2] = strlen( m_pimpl->m_myconv.to_bytes( ownerName.c_str() ).c_str() ) + 1;
    len[3] = strlen( m_pimpl->m_myconv.to_bytes( fieldName.c_str() ).c_str() ) + 1;
    len[4] = len[0] + len[1] + 1;
    std::unique_ptr<char[]> table( new char[len[0]] );
    std::unique_ptr<char[]> schema( new char[len[1]] );
    std::unique_ptr<char[]> owner( new char[len[2]] );
    std::unique_ptr<char[]> fieldNameReq( new char[len[3]]);
    std::unique_ptr<char[]> tname( new char[len[4]] );
    std::unique_ptr<char[]> formatName( new char[30] );
    std::unique_ptr<char[]> format( new char[254] );
    memset( table.get(), '\0', len[0] );
    memset( schema.get(), '\0', len[1] );
    memset( fieldNameReq.get(), '\0', len[3] );
    memset( tname.get(), '\0', len[4] );
    snprintf( table.get(), len[0], "%s", m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() );
    snprintf( schema.get(), len[1], "%s", m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str() );
    snprintf( fieldNameReq.get(), len[3], "%s", m_pimpl->m_myconv.to_bytes( fieldName.c_str() ).c_str() );
    snprintf( tname.get(), len[4], "%s.%s", m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str(), m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() );
    owner[0] = ' ';
    len[0]--; len[1]--; len[3]--; len[4]--;
    std::wstring query = L"SELECT * FROM abcatcol WHERE abc_tnam = ? AND abc_ownr = ? AND abc_cnam = ?";
    std::wstring query1 = L"SELECT * FROM abcatfmt WHERE abf_type = ?";
    std::wstring query2 = L"SELECT abv_name, abv_vald, abv_msg FROM abcatvld WHERE abv_type = ?";
    stmt = mysql_stmt_init( m_db );
    if( !stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_BIND params[3];
        unsigned long str_length1, str_length2, str_length3;
        params[0].buffer_type = MYSQL_TYPE_STRING;
        params[0].buffer = (char *) tname.get();
        params[0].buffer_length = strlen( tname.get() );
        params[0].is_null = 0;
        params[0].length = &str_length1;
        params[1].buffer_type = MYSQL_TYPE_STRING;
        params[1].buffer = (char *) owner.get();
        params[1].buffer_length = 1;
        params[1].is_null = 0;
        params[1].length = &str_length2;
        params[2].buffer_type = MYSQL_TYPE_STRING;
        params[2].buffer = (char *) fieldNameReq.get();
        params[2].buffer_length = strlen( fieldNameReq.get() );
        params[2].is_null = 0;
        params[2].length = &str_length3;
        if( mysql_stmt_bind_param( stmt, params ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_execute( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( !( mysql_store_result( m_db ) ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_BIND results[17];
        int tableId, fieldId;
#if MYSQL_VERSION_ID > 80001
        bool is_null[17], error[17];
#else
        char is_null[17], error[17];
#endif
        unsigned long length[17];
        results[0].buffer_type = MYSQL_TYPE_STRING;
        results[0].buffer = &table;
        results[0].buffer_length = 129;
        results[0].is_null = &is_null[0];
        results[0].length = &length[0];
        results[0].error = &error[0];
        results[1].buffer_type = MYSQL_TYPE_LONG;
        results[1].buffer = (char *)&tableId;
        results[1].is_null = &is_null[1];
        results[1].length = &length[1];
        results[1].error = &error[1];
        results[2].buffer_type = MYSQL_TYPE_STRING;
        results[2].buffer = &owner;
        results[2].buffer_length = 129;
        results[2].is_null = &is_null[2];
        results[2].length = &length[2];
        results[2].error = &error[2];
        results[3].buffer_type = MYSQL_TYPE_STRING;
        results[3].buffer = &fieldNameReq;
        results[3].buffer_length = 129;
        results[3].is_null = &is_null[3];
        results[3].length = &length[3];
        results[3].error = &error[3];
        results[4].buffer_type = MYSQL_TYPE_LONG;
        results[4].buffer = (char *)&fieldId;
        results[4].is_null = &is_null[4];
        results[4].length = &length[4];
        results[4].error = &error[4];
        results[5].buffer_type = MYSQL_TYPE_STRING;
        results[5].buffer = &label;
        results[5].buffer_length = 254;
        results[5].is_null = &is_null[5];
        results[5].length = &length[5];
        results[5].error = &error[5];
        results[6].buffer_type = MYSQL_TYPE_LONG;
        results[6].buffer = (char *) &labelAlignment;
        results[6].is_null = &is_null[6];
        results[6].length = &length[6];
        results[6].error = &error[6];
        results[7].buffer_type = MYSQL_TYPE_STRING;
        results[7].buffer = &heading;
        results[7].is_null = &is_null[7];
        results[7].length = &length[7];
        results[7].error = &error[7];
        results[8].buffer_type = MYSQL_TYPE_LONG;
        results[8].buffer = (char *) &headingAlignment;
        results[8].is_null = &is_null[8];
        results[8].length = &length[8];
        results[8].error = &error[8];
        results[9].buffer_type = MYSQL_TYPE_LONG;
        results[9].buffer = (char *) &justify;
        results[9].is_null = &is_null[9];
        results[9].length = &length[9];
        results[9].error = &error[9];
        results[10].buffer_type = MYSQL_TYPE_STRING;
        results[10].buffer =  &mask;
        results[10].is_null = &is_null[10];
        results[10].length = &length[10];
        results[10].error = &error[10];
        results[17].buffer_type = MYSQL_TYPE_STRING;
        results[17].buffer = &comment;
        results[17].buffer_length = 256;
        results[17].is_null = &is_null[17];
        results[17].length = &length[17];
        results[17].error = &error[17];
        if( mysql_stmt_bind_result( stmt, results) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        int res = mysql_stmt_fetch( stmt );
        switch( res )
        {
            case 1:
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
                break;
            }
            case 0:
            {
                field->GetFieldProperties().m_comment = m_pimpl->m_myconv.from_bytes( comment );
                field->GetFieldProperties().m_heading.m_label = m_pimpl->m_myconv.from_bytes( label );
                field->GetFieldProperties().m_heading.m_heading = m_pimpl->m_myconv.from_bytes( heading );
                field->GetFieldProperties().m_heading.m_labelAlignment = labelAlignment;
                field->GetFieldProperties().m_heading.m_headingAlignment = headingAlignment;
                field->GetFieldProperties().m_display.m_justify = justify;
                field->GetFieldProperties().m_display.m_format = m_pimpl->m_myconv.from_bytes( mask );
                field->GetFieldProperties().m_validations.m_fieldName = fieldName;
                break;
            }
            case MYSQL_NO_DATA:
            {
                field->GetFieldProperties().m_comment = L"";
                field->GetFieldProperties().m_heading.m_label = L"";
                field->GetFieldProperties().m_heading.m_heading = L"";
                field->GetFieldProperties().m_heading.m_labelAlignment = 0;
                field->GetFieldProperties().m_heading.m_headingAlignment = 1;
                field->GetFieldProperties().m_display.m_justify = 0;
                field->GetFieldProperties().m_display.m_format = L"";
                field->GetFieldProperties().m_validations.m_fieldName = fieldName;
                break;
            }
        }
    }
    if( !result )
    {
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        auto temp = field->GetFieldType();
        std::transform( temp.begin(), temp.end(), temp.begin(), [](wchar_t c) { return std::towlower( c ); } );
        if( temp == L"date" || temp == L"text" )
            type = 82;
        if( temp == L"datetime" || temp == L"time" || temp == L"timestamp" || temp == L"text" )
            type = 84;
        if( temp == L"real" || temp == L"integer" )
            type = 81;
        else
            type = 80;
        field->GetFieldProperties().m_display.m_formats[type].clear();
        stmt = mysql_stmt_init( m_db );
        if( !stmt )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str(), query1.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_BIND params[1];
        params[0].buffer_type = MYSQL_TYPE_LONG;
        params[0].buffer = (char *) &type;
        params[0].is_null = 0;
        params[0].length = 0;
        if( mysql_stmt_bind_param( stmt, params ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_execute( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( !( mysql_store_result( m_db ) ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_BIND results[2];
#if MYSQL_VERSION_ID > 80001
        bool is_null[17], error[17];
#else
        char is_null[17], error[17];
#endif
        unsigned long length[17];
        results[0].buffer_type = MYSQL_TYPE_STRING;
        results[0].buffer = &formatName;
        results[0].buffer_length = 30;
        results[0].is_null = &is_null[0];
        results[0].length = &length[0];
        results[0].error = &error[0];
        results[1].buffer_type = MYSQL_TYPE_STRING;
        results[1].buffer = &format;
        results[1].buffer_length = 254;
        results[1].is_null = &is_null[1];
        results[1].length = &length[1];
        results[1].error = &error[1];
        if( mysql_stmt_bind_result( stmt, results) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        while( !mysql_stmt_fetch( stmt ) )
        {
            field->GetFieldProperties().m_display.m_formats[type].push_back( std::make_pair( m_pimpl->m_myconv.from_bytes( formatName.get() ), m_pimpl->m_myconv.from_bytes( format.get() ) ) );
        }
    }
    if( !result )
    {
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

int MySQLDatabase::GetFieldProperties(const std::wstring &table, TableField *field, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    bool found = false;
    std::wstring schemaName, ownerName;
    for( std::map<std::wstring, std::vector<DatabaseTable *> >::iterator it = pimpl.m_tables.begin(); it != pimpl.m_tables.end(); ++it )
    {
        if( ( *it ).first == pimpl.m_dbName )
        {
            for( std::vector<DatabaseTable *>::iterator it1 = (*it).second.begin(); it1 < (*it).second.end() || !found; ++it1 )
            {
                if( ( *it1 )->GetTableName () == table )
                {
                    found = true;
                    schemaName = (*it1)->GetSchemaName();
                    ownerName = (*it1)->GetTableOwner();
                }
            }
        }
    }
    result = GetFieldProperties( table, schemaName, ownerName, field->GetFieldName(), field, errorMsg );
    return result;
}

int MySQLDatabase::ApplyForeignKey(std::wstring &command, const std::wstring &keyName, DatabaseTable &tableName, const std::vector<std::wstring> &foreignKeyFields, const std::wstring &refTableName, const std::vector<std::wstring> &refKeyFields, int deleteProp, int updateProp, bool logOnly, std::vector<FKField *> &newFK, bool isNew, int match, std::vector<std::wstring> &errorMsg)
{
    match = match;
    int result = 0;
    std::vector<std::wstring> origFields, refFields;
    std::wstring query, query1;
    FK_ONUPDATE updProp = NO_ACTION_UPDATE;
    FK_ONDELETE delProp = NO_ACTION_DELETE;
    if( !logOnly && mysql_query( m_db, "BEGIN" ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( L"Applying foreign key failed: " + err );
        result = 1;
    }
    if( !result )
    {
        query = L"ALTER TABLE ";
        query += tableName.GetSchemaName() + L"." + tableName.GetTableName() + L" ";
        query += L"ADD CONSTRAINT " + keyName + L" ";
        if( !isNew )
        {
            query1 = L"ALTER TABLE ";
            query1 += tableName.GetSchemaName() + L"." + tableName.GetTableName() + L" ";
            query1 += L"DROP FOREIGN KEY " + keyName + L";";
        }
        if( isNew )
        {
            query += L"FOREIGN KEY(";
            for( std::vector<FKField *>::const_iterator it1 = newFK.begin(); it1 < newFK.end(); it1++ )
            {
                query += (*it1)->GetOriginalFieldName();
                if( it1 == newFK.end() - 1 )
                    query += L") ";
                else
                    query += L",";
                origFields.push_back( (*it1)->GetOriginalFieldName() );
            }
            query += L"REFERENCES " + newFK.at( 0 )->GetReferencedTableName() + L"(";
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
            switch( deleteProp )
            {
            case 0:
                query += L"NO ACTION ";
                delProp = NO_ACTION_DELETE;
                break;
            case 1:
                query += L"RESTRICT ";
                delProp = RESTRICT_DELETE;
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
        }
        if( !logOnly )
        {
            if( !result && !query1.empty() )
            {
                if( mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str() ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( L"Applying foreign key failed: " + err );
                    result = 1;
                }
            }
            if( !result && mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( L"Applying foreign key failed: " + err );
                result = 1;
            }
            if( !result )
            {
                if( mysql_query( m_db, "COMMIT" ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( L"Applying foreign key failed: " + err );
                    result = 1;
                }
            }
            else
            {
                if( mysql_query( m_db, "ROLLBACK" ) )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( L"Applying foreign key failed: " + err );
                    result = 1;
                }
            }
        }
        else
        {
            command += query1 + L"\n\r";
            command += query + L"\n\r";
        }
    }
    return result;
}

int MySQLDatabase::DeleteTable(const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    std::wstring query = L"DROP TABLE ";
    query += tableName;
    int res = 0;
    if( mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        res = 1;
    }
    return res;
}

int MySQLDatabase::SetFieldProperties(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, const FieldProperties &prop, bool isLogOnly, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int res = 0;
    bool exist = IsFieldPropertiesExist( schemaName, tableName, ownerName, fieldName, errorMsg );
    if( exist )
    {
        command = L"INSERT INTO abcatcol(abc_tnam, abc_ownr, abc_cnam, abc_labl, abc_lpos, abc_hdr, abc_hpos, abc_cmnt) VALUES(";
        command += tableName;
        command += L", " + ownerName;
        command += L", " + fieldName;
        command += L", " + prop.m_heading.m_label;
        command += L", " + std::to_wstring( prop.m_heading.m_labelAlignment );
        command += L", " + prop.m_heading.m_heading;
        command += L", " + std::to_wstring( prop.m_heading.m_headingAlignment );
        command += L", " + prop.m_comment + L");";
    }
    else
    {
        command = L"UPDATE abcatcol SET abc_labl = ";
        command += prop.m_heading.m_label + L", abc_lpos = ";
        command += std::to_wstring( prop.m_heading.m_labelAlignment ) + L", abc_hdr = ";
        command += prop.m_heading.m_heading + L", abc_hpos = ";
        command += std::to_wstring( prop.m_heading.m_headingAlignment ) + L", abc_cmnt = ";
        command += prop.m_comment + L"WHERE abc_tnam = ";
        command += tableName + L" AND abc_ownr = ";
        command += ownerName + L" AND abc_cnam = ";
        command += fieldName + L";";
    }
    if( !isLogOnly )
    {
        if( mysql_query( m_db, m_pimpl->m_myconv.to_bytes( command.c_str() ).c_str() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            res = 1;
        }
    }
    return res;
}

int MySQLDatabase::TokenizeConnectionString(const std::wstring &connectStr, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring tmp = connectStr;
    while( !tmp.empty() )
    {
        std::wstring temp = tmp.substr( 0, tmp.find( ' ' ) );
        std::wstring temp1 = temp.substr( 0, temp.find( '=' ) );
        std::wstring temp2 = temp.substr( temp.find( '=' ) + 1 );
        if( temp1 == L"host" )
            m_pimpl->m_host = temp2;
        else if( temp1 == L"user" )
            m_pimpl->m_user = temp2;
        else if( temp1 == L"password" )
            m_pimpl->m_password = temp2;
        else if( temp1 == L"port" )
            m_port = std::stoi( temp2 );
        else if( temp1 == L"dbname" )
        {
            m_pimpl->m_dbName = temp2;
            connectToDatabase = true;
        }
        else if( temp1 == L"socket" )
            m_pimpl->m_socket = temp2;
        else if( temp1 == L"flags" )
        {
            int flags = std::stoi( temp2 );
            if( flags & 1 )
                m_flags |= CLIENT_CAN_HANDLE_EXPIRED_PASSWORDS;
            if( flags & 2 )
                m_flags |= CLIENT_COMPRESS;
            if( flags & 4 )
                m_flags |= CLIENT_FOUND_ROWS;
            if( flags & 8 )
                m_flags |= CLIENT_IGNORE_SIGPIPE;
            if( flags & 16 )
                m_flags |= CLIENT_IGNORE_SPACE;
            if( flags & 32 )
                m_flags |= CLIENT_INTERACTIVE;
            if( flags & 64 )
                m_flags |= CLIENT_LOCAL_FILES;
            if( flags & 128 )
                m_flags |= CLIENT_MULTI_RESULTS;
            if( flags & 256 )
                m_flags |= CLIENT_MULTI_STATEMENTS;
            if( flags & 512 )
                m_flags |= CLIENT_NO_SCHEMA;
            if( flags & 1024 )
                m_flags |= CLIENT_ODBC;
            if( flags & 2048 )
                m_flags |= CLIENT_SSL;
            if( flags & 4096 )
                m_flags |= CLIENT_REMEMBER_OPTIONS;
        }
        else
        {
            mysql_option option = MYSQL_DEFAULT_AUTH;
            if( temp1 == L"MYSQL_DEFAULT_AUTH" )
                option = MYSQL_DEFAULT_AUTH;
            if( temp1 == L"MYSQL_ENABLE_CLEARTEXT_PLUGIN" )
                option = MYSQL_ENABLE_CLEARTEXT_PLUGIN;
            if( temp1 == L"MYSQL_INIT_COMMAND" )
                option = MYSQL_INIT_COMMAND;
            if( temp1 == L"MYSQL_OPT_BIND" )
                option = MYSQL_OPT_BIND;
            if( temp1 == L"MYSQL_OPT_CAN_HANDLE_EXPIRED_PASSWORDS" )
                option = MYSQL_OPT_CAN_HANDLE_EXPIRED_PASSWORDS;
            if( temp1 == L"MYSQL_OPT_COMPRESS" )
                option = MYSQL_OPT_COMPRESS;
            if( temp1 == L"MYSQL_OPT_CONNECT_ATTR_DELETE" )
                option = MYSQL_OPT_CONNECT_ATTR_DELETE;
            if( option >= MYSQL_OPT_CONNECT_TIMEOUT && option <= MYSQL_OPT_SSL_MODE )
            {
                int res = mysql_options( m_db, option, m_pimpl->m_myconv.to_bytes( temp2.c_str() ).c_str() );
                if( res )
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                    errorMsg.push_back( err );
                    result = 1;
                    break;
                }
            }
        }
        tmp = tmp.substr( tmp.find( ' ' ) + 1 );
    }
    return result;
}

int MySQLDatabase::GetServerVersion(std::vector<std::wstring> &UNUSED(errorMsg))
{
    unsigned long version;
    int result = 0;
    version = mysql_get_server_version( m_db );
    pimpl.m_versionMajor = version / 10000;
    pimpl.m_versionMinor = ( ( version - pimpl.m_versionMajor ) * 10000 ) % 100;
    pimpl.m_versionRevision = version - ( pimpl.m_versionMajor * 10000 + pimpl.m_versionMinor * 100 );
    version = mysql_get_client_version();
    pimpl.m_clientVersionMajor = version / 10000;
    pimpl.m_clientVersionMinor = ( ( version - pimpl.m_clientVersionMajor ) * 10000 ) % 100;
    pimpl.m_clientVersionRevision = version - ( pimpl.m_clientVersionMajor * 10000 + pimpl.m_clientVersionMinor * 100 );
    return result;
}

int MySQLDatabase::DropForeignKey(std::wstring &command, DatabaseTable *table, const std::wstring &keyName, bool logOnly, const std::vector<FKField *> &fkFields, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query, err;
    query = L"ALTER TABLE ";
    query += table->GetSchemaName() + L"." + table->GetTableName() +L" ";
    query += L"DROP FOREIGN KEY " + keyName;
    if( !logOnly )
    {
        if( mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() ) )
        {
            err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
        else
        {
            table->DropForeignKey( keyName );
/*            bool found = false;
            std::map<unsigned long, std::vector<FKField *> > fKeys = table->GetForeignKeyVector();
            for( std::map<unsigned long, std::vector<FKField *> >::iterator it = fKeys.begin(); it != fKeys.end() && !found; ++it )
                for( std::vector<FKField *>::iterator it1 = (*it).second.begin(); it1 != (*it).second.end() && !found; )
                {
                    if( (*it1)->GetFKName() == keyName )
                    {
                        found = true;
                        delete (*it1);
                        (*it1) = NULL;
                        it1 = (*it).second.erase( it1 );
                    }
                    else
                        ++it1;
                }*/
        }
    }
    else
        command = query;
    return result;
}

int MySQLDatabase::NewTableCreation(std::vector<std::wstring> &errorMsg)
{
    std::map<std::wstring, std::vector<TableDefinition> > defs;
    int count = 0;
    int result = 0;
    MYSQL_RES *results = nullptr;
    std::wstring query = L"SELECT t.table_catalog AS catalog, t.table_schema, t.table_name, \"\" AS owner, CASE WHEN t.engine = 'InnoDB' THEN (SELECT st.table_id FROM information_schema.INNODB_TABLES st WHERE CONCAT(t.table_schema,'/', t.table_name) = st.name) ELSE (SELECT 0) END AS id FROM information_schema.tables t WHERE t.table_type = 'BASE TABLE' OR t.table_type = 'VIEW';";
    auto res = mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str() );
    if( res )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    else
    {
        results = mysql_use_result( m_db );
        if( !results )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
        else
        {
            auto row =  mysql_fetch_row( results );
            while( row )
            {
                auto catalog = m_pimpl->m_myconv.from_bytes( row[0] );
                auto schema = m_pimpl->m_myconv.from_bytes( row[1] );
                auto table = m_pimpl->m_myconv.from_bytes( row[2] );
                defs[catalog].push_back( TableDefinition( catalog, schema, table ) );
                count++;
                row =  mysql_fetch_row( results );
            }
            if( !row && mysql_errno( m_db ) != 0 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
    }
    mysql_free_result( results );
    return result;
}

int MySQLDatabase::AddDropTable(const std::wstring &catalog, const std::wstring &schemaName, const std::wstring &tableName, bool tableAdded, std::vector<std::wstring> &errorMsg)
{
    int result = 0, res;
    int numFields = 0, numIndexes = 0;
    long tableId = 0;
    MYSQL_BIND params[3], results1[8], results2[9];
    DatabaseTable *table = nullptr;
    unsigned long len[3], length1[8];
    MYSQL_STMT *res1 = NULL, *res2 = NULL, *res3 = NULL;
    MYSQL_RES *meta1 = nullptr, *meta2 = nullptr, *meta3 = nullptr;
    char constraintName[64], fieldName[64], fieldDefault[64], refTableSchema[64], refTableField[64], refTableName[64], updateCon[64], deleteCon[64], fieldType[64], nullable[5], extra[63];
    short ordinal = 0;
    std::map<unsigned long,std::vector<FKField *> > foreign_keys;
    int stringLength, precision, scale, pk_flag;
    std::vector<TableField *> fields;
    std::vector<std::wstring> fk_names, indexes, pk;
    std::vector<std::wstring> origFields, refFelds;
    FK_ONUPDATE update_constraint = NO_ACTION_UPDATE;
    FK_ONDELETE delete_constraint = NO_ACTION_DELETE;
    std::unique_ptr<char[]> str_data1, str_data2, str_data3;
#if MYSQL_VERSION_ID > 80001
    bool isNull1[8], err1[8], isNull2[9], err2[9];
#else
    char isNull1[8], err1[8], isNull2[9], err2[9];
#endif
    if( tableAdded )
    {
        res = mysql_query( m_db, "SET SESSION net_read_timeout = 600" );
        if( res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
        if( !result )
        {
            res = mysql_query( m_db, "SET SESSION net_write_timeout = 600" );
            if( res )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            res = mysql_query( m_db, "SET SESSION wait_timeout = 28800" );
            if( res )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        std::wstring owner = L"";
        std::wstring query2 = L"SELECT cols.column_name, cols.data_type, cols.character_maximum_length, cols.numeric_precision, cols.numeric_scale, cols.column_default, cols.is_nullable, cols.extra, (CASE WHEN kcu.column_name = cols.column_name THEN 1 ELSE 0 END) as pk_flag FROM information_schema.columns cols, information_schema.key_column_usage kcu WHERE kcu.constraint_name = 'PRIMARY' AND kcu.table_schema = cols.table_schema AND kcu.table_name = cols.table_name AND cols.table_catalog = ? AND cols.table_schema = ? AND cols.table_name = ? ORDER BY cols.ordinal_position";
        std::wstring query3 = L"SELECT kcu.constraint_name, kcu.column_name, kcu.ordinal_position, kcu.referenced_table_schema, kcu.referenced_table_name, kcu.referenced_column_name, rc.update_rule, rc.delete_rule FROM information_schema.key_column_usage kcu, information_schema.referential_constraints rc WHERE kcu.constraint_name = rc.constraint_name AND kcu.table_catalog = ? AND kcu.table_schema = ? AND kcu.table_name = ?";
        std::wstring query4 = L"SELECT index_name FROM information_schema.statistics WHERE table_catalog = ? AND table_schema = ? AND table_name = ?";
        memset( params, 0, sizeof( params ) );
        if( !result )
        {
            if( GetTableId( catalog, schemaName, tableName, tableId, errorMsg ) )
                result = 1;
        }
        if( !result )
        {
            res1 = mysql_stmt_init( m_db );
            if( !res1 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_prepare( res1, m_pimpl->m_myconv.to_bytes( query3.c_str() ).c_str(), query3.length() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            memset( params, 0, sizeof( params ) );
            len[0] = strlen( m_pimpl->m_myconv.to_bytes( catalog.c_str() ).c_str() ) + 1;
            len[1] = strlen( m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str() ) + 1;
            len[2] = strlen( m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() ) + 1;
            str_data1.reset( new char[len[0]] );
            str_data2.reset( new char[len[1]] );
            str_data3.reset( new char[len[2]] );
            memset( str_data1.get(), '\0', len[0] );
            memset( str_data2.get(), '\0', len[1] );
            memset( str_data3.get(), '\0', len[2] );
            snprintf( str_data1.get(), len[0], "%s", m_pimpl->m_myconv.to_bytes( catalog.c_str() ).c_str() );
            snprintf( str_data2.get(), len[1], "%s", m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str() );
            snprintf( str_data3.get(), len[2], "%s", m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() );
            len[0]--; len[1]--; len[2]--;
            params[0].buffer_type = MYSQL_TYPE_STRING;
            params[0].buffer = (char*) str_data1.get();
            params[0].buffer_length = len[0];
            params[0].is_null = 0;
            params[0].length = &len[0];

            params[1].buffer_type = MYSQL_TYPE_STRING;
            params[1].buffer = (char*) str_data2.get();
            params[1].buffer_length = len[1];
            params[1].is_null = 0;
            params[1].length = &len[1];

            params[2].buffer_type = MYSQL_TYPE_STRING;
            params[2].buffer = (char*) str_data3.get();
            params[2].buffer_length = len[2];
            params[2].is_null = 0;
            params[2].length = &len[2];

            if( mysql_stmt_bind_param( res1, params ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_execute( res1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            meta1 = mysql_stmt_result_metadata( res1 );
            if( !meta1 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            memset( results1, 0, sizeof( results1 ) );
            length1[0] = 64;
            results1[0].buffer_type = MYSQL_TYPE_STRING;
            results1[0].buffer = &constraintName;
            results1[0].buffer_length = 64;
            results1[0].is_null = &isNull1[0];
            results1[0].error = &err1[0];
            results1[0].length = &length1[0];

            length1[1] = 64;
            results1[1].buffer_type = MYSQL_TYPE_STRING;
            results1[1].buffer_length = 64;
            results1[1].buffer = &fieldName;
            results1[1].is_null = &isNull1[1];
            results1[1].error = &err1[1];
            results1[1].length = &length1[1];

            length1[2] = 64;
            results1[2].buffer_type = MYSQL_TYPE_SHORT;
            results1[2].buffer_length = 64;
            results1[2].buffer = &ordinal;
            results1[2].is_null = &isNull1[2];
            results1[2].error = &err1[2];
            results1[2].length = &length1[2];

            length1[3] = 64;
            results1[3].buffer_type = MYSQL_TYPE_STRING;
            results1[3].buffer = &refTableSchema;
            results1[3].buffer_length = 64;
            results1[3].is_null = &isNull1[3];
            results1[3].error = &err1[3];
            results1[3].length = &length1[3];

            length1[4] = 64;
            results1[4].buffer_type = MYSQL_TYPE_STRING;
            results1[4].buffer = &refTableName;
            results1[4].buffer_length = 64;
            results1[4].is_null = &isNull1[4];
            results1[4].error = &err1[4];
            results1[4].length = &length1[4];

            length1[5] = 64;
            results1[5].buffer_type = MYSQL_TYPE_STRING;
            results1[5].buffer = &refTableField;
            results1[5].buffer_length = 64;
            results1[5].is_null = &isNull1[5];
            results1[5].error = &err1[5];
            results1[5].length = &length1[5];

            length1[6] = 64;
            results1[6].buffer = &updateCon;
            results1[6].buffer_length = 64;
            results1[6].is_null = &isNull1[6];
            results1[6].length = &length1[6];
            results1[6].error = &err1[6];

            length1[7] = 64;
            results1[7].buffer = &deleteCon;
            results1[7].buffer_length = 64;
            results1[7].is_null = &isNull1[7];
            results1[7].length = &length1[7];
            results1[7].error = &err1[6];

            if( mysql_stmt_bind_result( res1, results1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            while( true )
            {
                switch( res = mysql_stmt_fetch( res1 ) )
                {
                case 0:
                {
                    if( !strcmp( updateCon, "SET NULL" ) )
                        update_constraint = SET_NULL_UPDATE;
                    if( !strcmp( updateCon, "SET DEFAULT" ) )
                        update_constraint = SET_DEFAULT_UPDATE;
                    if( !strcmp( updateCon, "RESTRICT" ) )
                        update_constraint = RESTRICT_UPDATE;
                    if( !strcmp( deleteCon, "CASCADE" ) )
                        delete_constraint = CASCADE_DELETE;
                    if( !strcmp( deleteCon, "SET NULL" ) )
                        delete_constraint = SET_NULL_DELETE;
                    if( !strcmp( deleteCon, "SET DEFAULT" ) )
                        delete_constraint = SET_DEFAULT_DELETE;
                    if( !strcmp( deleteCon, "RESTRICT" ) )
                        delete_constraint = RESTRICT_DELETE;
//                id, name, orig_schema, table_name, original_field, ref_schema, ref_table, referenced_field, origFields, refFields, update_constraint, delete_constraint, match = -1
                    foreign_keys[ordinal].push_back( new FKField( ordinal, m_pimpl->m_myconv.from_bytes( constraintName ), schemaName, tableName, m_pimpl->m_myconv.from_bytes( fieldName ),
                                                               m_pimpl->m_myconv.from_bytes( refTableSchema ),
                                                               m_pimpl->m_myconv.from_bytes( refTableName ),
                                                               m_pimpl->m_myconv.from_bytes( refTableField ),
                                                               origFields, refFelds,
                                                               update_constraint, delete_constraint ) );
                    fk_names.push_back( m_pimpl->m_myconv.from_bytes( fieldName ) );
                    break;
                }
                case 1:
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                    errorMsg.push_back( err );
                    result = 1;
                    break;
                }
                case MYSQL_NO_DATA:
                    break;
                }
                if( res == MYSQL_NO_DATA || result )
                    break;
            }
        }
        if( !result )
        {
            if( mysql_stmt_free_result( res1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_close( res1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            res2 = mysql_stmt_init( m_db );
            if( !res2 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_prepare( res2, m_pimpl->m_myconv.to_bytes( query2.c_str() ).c_str(), query2.length() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_bind_param( res2, params ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_execute( res2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            meta2 = mysql_stmt_result_metadata( res2 );
            if( !meta2 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            memset( results2, 0, sizeof( results2 ) );
            results2[0].buffer_type = MYSQL_TYPE_STRING;
            results2[0].buffer = &fieldName;
            results2[0].buffer_length = 63;
            results2[0].is_null = &isNull2[0];
            results2[0].length = &len[0];
            results2[0].error = &err2[0];
            results2[1].buffer_type = MYSQL_TYPE_STRING;
            results2[1].buffer = &fieldType;
            results2[1].buffer_length = 63;
            results2[1].is_null = &isNull2[1];
            results2[1].length = &len[1];
            results2[1].error = &err2[1];
            results2[2].buffer_type = MYSQL_TYPE_LONG;
            results2[2].buffer = (char *) &stringLength;
            results2[2].is_null = &isNull2[2];
            results2[2].length = &len[2];
            results2[2].error = &err2[2];
            results2[3].buffer_type = MYSQL_TYPE_LONG;
            results2[3].buffer = (char *) &precision;
            results2[3].is_null = &isNull2[3];
            results2[3].length = &len[3];
            results2[3].error = &err2[3];
            results2[4].buffer_type = MYSQL_TYPE_LONG;
            results2[4].buffer = (char *) &scale;
            results2[4].is_null = &isNull2[4];
            results2[4].length = &len[4];
            results2[4].error = &err2[4];
            results2[5].buffer_type = MYSQL_TYPE_STRING;
            results2[5].buffer = &fieldDefault;
            results2[5].buffer_length = 63;
            results2[5].is_null = &isNull2[5];
            results2[5].length = &len[5];
            results2[5].error = &err2[5];
            results2[6].buffer_type = MYSQL_TYPE_STRING;
            results2[6].buffer = &nullable;
            results2[6].buffer_length = 5;
            results2[6].is_null = &isNull2[6];
            results2[6].length = &len[6];
            results2[6].error = &err2[6];
            results2[7].buffer_type = MYSQL_TYPE_STRING;
            results2[7].buffer = &extra;
            results2[7].buffer_length = 63;
            results2[7].is_null = &isNull2[7];
            results2[7].length = &len[7];
            results2[7].error = &err2[7];
            results2[8].buffer_type = MYSQL_TYPE_LONG;
            results2[8].buffer = (char *) &pk_flag;
            results2[8].is_null = &isNull2[8];
            results2[8].length = &len[8];
            results2[8].error = &err2[8];
            if( mysql_stmt_bind_result( res2, results2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_store_result( res2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            while( true )
            {
                switch( res = mysql_stmt_fetch( res2 ) )
                {
                case 0:
                {
                    int fieldSize, fieldPrecision;
                    std::wstring def;
                    std::wstring name = m_pimpl->m_myconv.from_bytes( fieldName );
                    std::wstring type = m_pimpl->m_myconv.from_bytes( fieldType );
                    if( !results2[5].is_null )
                        def = m_pimpl->m_myconv.from_bytes( fieldDefault );
                    else
                        def = L"";
                    auto isnull = m_pimpl->m_myconv.from_bytes( nullable ) == L"YES" ? true : false;
                    if( isNull2[2] )
                    {
                        fieldSize = precision;
                        fieldPrecision = scale;
                    }
                    else
                    {
                        fieldSize = stringLength;
                        fieldPrecision = 0;
                    }
                    auto autoincrement = strcmp( extra, "auto_increment" ) ? false : true;
                    TableField *field = new TableField( name, type, fieldSize, fieldPrecision, schemaName + L"." + tableName + L"." + name, def, isnull, autoincrement, pk_flag, std::find( fk_names.begin(), fk_names.end(), name ) != fk_names.end() );
                    field->SetOwnerTable( schemaName, L"", tableName );
                    if( GetFieldProperties( tableName, schemaName, L"", name, field, errorMsg ) )
                    {
                        fields.erase( fields.begin(), fields.end() );
                        pk.erase( pk.begin(), pk.end() );
                        foreign_keys.erase( foreign_keys.begin(), foreign_keys.end() );
                        numFields = 0;
                        result = 1;
                        break;
                    }
                    fields.push_back( field );
                    if( pk_flag )
                        pk.push_back( name );
                    numFields++;
                    break;
                }
                case 1:
                {
                    std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                    errorMsg.push_back( err );
                    result = 1;
                }
                case MYSQL_NO_DATA:
                    break;
                }
                if( res == MYSQL_NO_DATA || result )
                    break;
            }
        }
        if( !result )
        {
            if( mysql_stmt_free_result( res2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res2 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_close( res2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            table = new DatabaseTable( tableName, schemaName, fields, pk, foreign_keys );
            table->SetFullName( catalog + L"." + schemaName + L"." + tableName );
            table->SetCatalog( catalog );
            table->SetNumberOfFields( numFields );
            table->SetTableOwner( L"" );
            if( GetTableProperties( table, errorMsg ) )
            {
                fields.erase( fields.begin(), fields.end() );
                foreign_keys.erase( foreign_keys.begin(), foreign_keys.end() );
                pk.erase( pk.begin(), pk.end() );
                delete table;
                table = nullptr;
                result = 1;
            }
        }
        if( !result )
        {
            res3 = mysql_stmt_init( m_db );
            if( !res3 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_prepare( res3, m_pimpl->m_myconv.to_bytes( query4.c_str() ).c_str(), query4.length() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_bind_param( res3, params ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_execute( res3 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            meta3 = mysql_stmt_result_metadata( res3 );
            if( !meta3 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            memset( results2, '\0', sizeof( results2 ) );

            results2[0].buffer_type = MYSQL_TYPE_STRING;
            results2[0].buffer = fieldName;
            results2[0].buffer_length = 64;;
            results2[0].is_null = &isNull2[0];
            results2[0].error = &err2[0];

            if( mysql_stmt_bind_result( res3, results2 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_store_result( res3 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            while( !mysql_stmt_fetch( res3 ) )
            {
                indexes.push_back( m_pimpl->m_myconv.from_bytes( fieldName ) );
                numIndexes++;
            }
            table->SetIndexNames( indexes );
            table->SetNumberOfIndexes( numIndexes );
            pimpl.m_tables[catalog].push_back( table );
            fields.erase( fields.begin(), fields.end() );
            foreign_keys.erase( foreign_keys.begin(), foreign_keys.end() );
            fk_names.clear();
        }
        if( !result )
        {
            if( mysql_stmt_free_result( res3 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            if( mysql_stmt_close( res3 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res3 ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
    }
    return result;
}

bool MySQLDatabase::IsFieldPropertiesExist(const std::wstring &schemaName, const std::wstring &tableName, const std::wstring &ownerName, const std::wstring &fieldName, std::vector<std::wstring> &errorMsg)
{
    bool exist = false;
    std::wstring query = L"SELECT 1 FROM abcatcol WHERE abc_tnam = ? AND abc_ownr = ? AND abc_cnam = ?;";
    MYSQL_BIND bind[3];
    unsigned long str_len1, str_len2, str_len3;
    MYSQL_STMT *res = mysql_stmt_init( m_db );
    if( res )
    {
        if( !mysql_stmt_prepare( res, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str (), query.length () ) )
        {
            bind[0].buffer_type = MYSQL_TYPE_STRING;
            bind[0].buffer = (char *) m_pimpl->m_myconv.to_bytes( schemaName.c_str() ).c_str();
            bind[0].buffer_length = strlen( m_pimpl->m_myconv.to_bytes( tableName.c_str() ).c_str() );
            bind[0].is_null = 0;
            bind[0].length = &str_len1;
            bind[1].buffer_type = MYSQL_TYPE_STRING;
            bind[1].buffer = (char *) m_pimpl->m_myconv.to_bytes( ownerName.c_str() ).c_str();
            bind[1].buffer_length = strlen( m_pimpl->m_myconv.to_bytes( ownerName.c_str() ).c_str() );
            bind[1].is_null = 0;
            bind[1].length = &str_len2;
            bind[2].buffer_type = MYSQL_TYPE_STRING;
            bind[2].buffer = (char *) m_pimpl->m_myconv.to_bytes( fieldName.c_str() ).c_str();
            bind[2].buffer_length = strlen( m_pimpl->m_myconv.to_bytes( fieldName.c_str() ).c_str() );
            bind[2].is_null = 0;
            bind[2].length = &str_len3;
            if( !mysql_stmt_bind_param( res, bind ) )
            {
                str_len1 = bind[0].buffer_length;
                str_len2 = bind[1].buffer_length;
                str_len3 = bind[2].buffer_length;
                if( !mysql_stmt_execute( res ) )
                {
                    if( mysql_stmt_affected_rows( res ) )
                        exist = true;
                }
                else
                {
                    errorMsg.push_back( m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) ) );
                }
            }
            else
            {
                errorMsg.push_back( m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) ) );
            }
        }
        else
        {
            errorMsg.push_back( m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) ) );
        }
    }
    else
    {
        errorMsg.push_back( m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) ) );
    }
    return exist;
}

int MySQLDatabase::PrepareStatement(const std::wstring &schemaName, const std::wstring &tableName, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query = L"SELECT * FROM ";
    query += schemaName + L"." + tableName;
    m_stmt = mysql_stmt_init( m_db );
    if( !m_stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( m_stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_execute( m_stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

int MySQLDatabase::EditTableData(std::vector<DataEditFiield> &row, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    return result;

}

int MySQLDatabase::FinalizeStatement(std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    if( mysql_stmt_close( m_stmt ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
        errorMsg.push_back( err );
        result = 1;
    }
    return result;

}

int MySQLDatabase::GetTableCreationSyntax(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &syntax, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    return result;
}

int MySQLDatabase::AttachDatabase(const std::wstring &catalog, const std::wstring &schema, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    return result;
}

int MySQLDatabase::GetDatabaseNameList(std::vector<std::wstring> &names, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    return result;
}

int MySQLDatabase::GetTableId(const std::wstring &UNUSED(catalog), const std::wstring &schema, const std::wstring &table, long &id, std::vector<std::wstring> &errors)
{
    std::wstring query1 = L"SELECT st.table_id FROM information_schema.tables t, information_schema.innodb_tables st WHERE st.name = CONCAT(t.table_schema,'/',t.table_name) AND t.table_schema = ? AND t.table_name = ? AND t.engine = 'InnoDB';";
    int result = 0;
    long tableId = 0;
    unsigned long str_length1 = 0, str_length2 = 0;
    MYSQL_RES *prepare_meta_result = nullptr;
    auto res1 = mysql_stmt_init( m_db );
    if( !res1 )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
        errors.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( res1, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str(), query1.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
            errors.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_BIND params[2];
        memset( params, 0, sizeof( params ) );
        str_length1 = strlen( m_pimpl->m_myconv.to_bytes( schema.c_str() ).c_str() ) + 1;
        str_length2 = strlen( m_pimpl->m_myconv.to_bytes( table.c_str() ).c_str() ) + 1;
        std::unique_ptr<char[]> str_data1( new char[str_length1] );
        std::unique_ptr<char[]> str_data2( new char[str_length2] );
        memset( str_data1.get(), '\0', str_length1 );
        memset( str_data2.get(), '\0', str_length2 );
        snprintf( str_data1.get(), str_length1, "%s", m_pimpl->m_myconv.to_bytes( schema.c_str() ).c_str() );
        snprintf( str_data2.get(), str_length2, "%s", m_pimpl->m_myconv.to_bytes( table.c_str() ).c_str() );
        str_length1--; str_length2--;
        params[0].buffer_type = MYSQL_TYPE_STRING;
        params[0].buffer = (char *) str_data1.get();
        params[0].buffer_length = str_length1;
        params[0].is_null = 0;
        params[0].length = &str_length1;
        params[1].buffer_type = MYSQL_TYPE_STRING;
        params[1].buffer = (char *) str_data2.get();
        params[1].buffer_length = str_length2;
        params[1].is_null = 0;
        params[1].length = &str_length2;
        if( mysql_stmt_bind_param( res1, params ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
            errors.push_back( err );
            result = 1;
        }
        if( !result )
        {
            if( mysql_stmt_execute( res1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errors.push_back( err );
                result = 1;
            }
        }
        if( !result )
        {
            prepare_meta_result = mysql_stmt_result_metadata( res1 );
            if( !prepare_meta_result )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errors.push_back( err );
               result = 1;
            }
        }
    }
    if( !result )
    {
        MYSQL_BIND results1[1];
#if MYSQL_VERSION_ID > 80001
        bool is_null[1], error[1];
#else
        char is_null[1], error[1];
#endif
        unsigned long length[1];
        memset( results1, 0, sizeof( results1 ) );
        results1[0].buffer_type = MYSQL_TYPE_LONG;
        results1[0].buffer = (char *) &tableId;
        results1[0].is_null = &is_null[0];
        results1[0].error = &error[0];
        results1[0].length = &length[0];
        if( mysql_stmt_bind_result( res1, results1 ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
            errors.push_back( err );
            result = 1;
        }
        if( !result )
        {
            if( mysql_stmt_store_result( res1 ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errors.push_back( err );
                result = 1;
            }
        }
        auto rows = mysql_stmt_num_rows( res1 );
        if( !result )
        {
            int fetch;
            while( true )
            {
                fetch = mysql_stmt_fetch( res1 );
                if( fetch == 1 || fetch == MYSQL_NO_DATA )
                    break;
                else if( !fetch )
                    id = tableId;
            }
            if( fetch == 1 )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
                errors.push_back( err );
                result = 1;
            }
        }
        if( !result )
            mysql_free_result( prepare_meta_result );
    }
    if( !result )
    {
        if( mysql_stmt_close( res1 ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( res1 ) );
            errors.push_back( err );
            result = 1;
        }
    }
    return result;
}

int MySQLDatabase::GetQueryRow(const std::wstring &query, std::vector<std::wstring> &values)
{
    auto result = 0;
    return result;
}

int MySQLDatabase::AddUpdateFormat(bool isAdd, const ColumnFormatDefinitions &format, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query;
    if( isAdd )
        query = L"INSERT INTO abcatfmt VALUES(?, ?, ?, ?)";
    else
        query = L"UPDATE abcatfmt SET abf_name = ?, abf_frmt = ?, abf_type = ?, abf_cntr = ? WHERE abf_name = ?";
    m_stmt = mysql_stmt_init( m_db );
    if( !m_stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( m_stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_stmt_error( m_stmt ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
    }
    return result;
}

int MySQLDatabase::CreateUpdateValidationRule(bool isNew, const std::wstring &name, const std::wstring &rule, const int type, const std::wstring &message, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring errorMessage;
    std::wstring query = L"";
    if( isNew )
        query = L"INSERT INTO \"abcatvld\"(\"abv_name\", \"abv_vald\", \"abv_type\", \"abv_cntr\", \"abv_msg\") VALUES( ?, ?, ?, 0, ?)";
    else
        query = L"UPDATE \"abcatvld\" SET \"abv_name\" = ?, \"abv_vald\" = ?, \"abv_type\" = ?, \"abv_cntr\" = 0, \"abv_msg\" = ? WHERE \"abv_name\" = ?1";
    return result;
}

int MySQLDatabase::GetTablespacesList(std::vector<std::wstring> &UNUSED(list), std::vector<std::wstring> &UNUSED(errorMsg))
{
    return 0;
}

int MySQLDatabase::GetTableFields(const std::wstring &catalog, const std::wstring &schema, const std::wstring &table, std::vector<std::wstring> &fields, std::vector<std::wstring> &errors)
{
    int result = 0;
    return result;
}

int MySQLDatabase::EditPrimaryKey(const std::wstring &UNUSED(catalogNamme), const std::wstring &schemaName, const std::wstring &tableName, const std::vector<std::wstring> &newKey, std::shared_ptr<PKOptions> &opts, bool isLog, std::wstring &command, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    std::wstring query1, query2, query3;
    MYSQL_RES *res;
    std::wstring primaryKeyName;
    if( isLog )
    {
        // 1. Find constraint name
        query1 = L"SELECT CONSTRAINT_NAME FROM INFORMATION_SCHEMA.TABLE_CONSTRAINTS WHERE TABLE_NAME = '" + tableName + L"' AND TABLE_SCHEMA = '" + schemaName + L"' AND CONSTRAINT_TYPE = 'PRIMARY KEY';";
        // 2. Drop PK
        query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY";
        // 3. Re-add PK
        query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD PRIMARY KEY (column1, column2);";
    }
    else
    {
        // 1. Find constraint name
        query1 = L"SELECT CONSTRAINT_NAME FROM INFORMATION_SCHEMA.TABLE_CONSTRAINTS WHERE TABLE_NAME = '" + tableName + L"' AND TABLE_SCHEMA = '" + schemaName + L"' AND CONSTRAINT_TYPE = 'PRIMARY KEY';";
        // 2. Drop PK
        query2 = L"ALTER TABLE " + schemaName + L"." + tableName + L" DROP PRIMARY KEY";
        // 3. Re-add PK
        query3 = L"ALTER TABLE " + schemaName + L"." + tableName + L" ADD PRIMARY KEY (column1, column2);";"";
    }
    if( !isLog )
    {
        if( mysql_query( m_db, "BEGIN" ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( isLog )
            command += query1;
        else
        {
            if( mysql_query( m_db, m_pimpl->m_myconv.to_bytes( query1.c_str() ).c_str() ) )
            {
                std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
                errorMsg.push_back( err );
                result = 1;
            }
        }
    }
    if( !result )
    {
        res = mysql_store_result( m_db );
        if( !res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        while( auto row = mysql_fetch_row( res ) )
        {
            primaryKeyName = m_pimpl->m_myconv.from_bytes( row[0] );
        }
    }
    return result;
}

int MySQLDatabase::GetCreateDBOptions(CreateDBOptions &options, std::vector<std::wstring> &errorMsg)
{
    int result = 0;
    static_cast<MySQLCreateDBOptions &>( options ).m_charSets.emplace_back( new CharSet( std::make_tuple( L"Default", L"Default", L"Default" ) ) );
    static_cast<MySQLCreateDBOptions &>( options ).m_collations[L"Default"].push_back( std::make_tuple( L"Default", true, true ) );
    MYSQL_RES *res = nullptr;
    if( mysql_query( m_db, "SHOW CHARACTER SET" ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        res = mysql_store_result( m_db );
        if( !res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_ROW row;
        while( ( row = mysql_fetch_row( res ) ) )
        {
            static_cast<MySQLCreateDBOptions &>( options ).m_charSets.emplace_back( new CharSet( std::make_tuple( m_pimpl->m_myconv.from_bytes( row[0] ), m_pimpl->m_myconv.from_bytes( row[2] ), m_pimpl->m_myconv.from_bytes( row[1] )  ) ) );
        }
        mysql_free_result( res );
    }
    if( mysql_query( m_db, "SHOW COLLATION" ) )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        res = mysql_store_result( m_db );
        if( !res )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        MYSQL_ROW row;
        while( ( row = mysql_fetch_row( res ) ) )
        {
            bool def = true, comp = true;
            if( m_pimpl->m_myconv.from_bytes( row[3] ) != L"Y" )
                def = false;
            if( m_pimpl->m_myconv.from_bytes( row[4] ) != L"Y" )
                comp = false;
            static_cast<MySQLCreateDBOptions &>( options ).m_collations[m_pimpl->m_myconv.from_bytes( row[1] )].push_back( std::make_tuple( m_pimpl->m_myconv.from_bytes( row[0] ), def, comp ) );
        }
        mysql_free_result( res );
    }
    return result;
}

int MySQLDatabase::GetFieldStyles(std::map<std::wstring, std::vector<std::shared_ptr<EditStyleSet> > > &styles, std::vector<std::wstring> &errorMsg)
{
    int result = 0, type, seqn, flag;
    char styleName[30], editValue[254], work[32];
    unsigned long len[6];
    MYSQL_STMT *stmt;
    MYSQL_BIND results[6];
#if MYSQL_VERSION_ID > 80001
    bool is_null[6] = {false, false, false, false, false, false}, errors[6] = { false, false, false, false, false, false };
#else
    char is_null[6], errors[6];
#endif
    MYSQL_RES *meta;
    std::wstring query = L"SELECT abe_name, abe_type, abe_seqn, abe_edit, abe_flag, abe_work FROM abcatedt";
    stmt = mysql_stmt_init( m_db );
    if( !stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_execute( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        meta = mysql_stmt_result_metadata( stmt );
        if( !meta )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        memset( results, 0, sizeof( results ) );
        results[0].buffer_type = MYSQL_TYPE_STRING;
        results[0].buffer = (char *)styleName;
        results[0].buffer_length = 30;
        results[0].is_null = &is_null[0];
        results[0].length = &len[0];
        results[0].error = &errors[0];
        results[1].buffer_type = MYSQL_TYPE_LONG;
        results[1].buffer = (char *)&type;
        results[1].is_null = &is_null[1];
        results[1].length = &len[1];
        results[1].error = &errors[1];
        results[2].buffer_type = MYSQL_TYPE_LONG;
        results[2].buffer = (char *)&seqn;
        results[2].is_null = &is_null[2];
        results[2].length = &len[2];
        results[2].error = &errors[2];
        results[3].buffer_type = MYSQL_TYPE_STRING;
        results[3].buffer = (char *)editValue;
        results[3].buffer_length = 254;
        results[3].is_null = &is_null[3];
        results[3].length = &len[3];
        results[3].error = &errors[3];
        results[4].buffer_type = MYSQL_TYPE_LONG;
        results[4].buffer = (char *)&flag;
        results[4].buffer_length = 0;
        results[4].is_null = &is_null[4];
        results[4].length = &len[4];
        results[4].error = &errors[4];
        results[5].buffer_type = MYSQL_TYPE_STRING;
        results[5].buffer = (char *)work;
        results[5].buffer_length = 32;
        results[5].is_null = &is_null[5];
        results[5].length = &len[5];
        results[5].error = &errors[5];
        if( mysql_stmt_bind_result( stmt, results ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_store_result( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        while( !mysql_stmt_fetch( stmt ) )
        {

        }
    }
    if( !result )
    {
        mysql_free_result( meta );
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

int MySQLDatabase::GetValidatorStyle(std::vector<std::shared_ptr<ValidatorSet> > &validators, std::vector<std::wstring> &errorMsg)
{
    int result = 0, type = 0;
    char validationName[30], validationRule[254], validationError[254];
    unsigned long len[3];
    MYSQL_STMT *stmt;
    MYSQL_BIND results[4];
#if MYSQL_VERSION_ID > 80001
    bool is_null[4] = {false, false, false, false}, errors[4] = { false, false, false, false };
#else
    char is_null[4], errors[4];
#endif
    MYSQL_RES *meta;
    std::wstring query = L"SELECT abv_type, abv_name, abv_vald, abv_msg FROM abcatvld";
    stmt = mysql_stmt_init( m_db );
    if( !stmt )
    {
        std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
        errorMsg.push_back( err );
        result = 1;
    }
    if( !result )
    {
        if( mysql_stmt_prepare( stmt, m_pimpl->m_myconv.to_bytes( query.c_str() ).c_str(), query.length() ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_execute( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        meta = mysql_stmt_result_metadata( stmt );
        if( !meta )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        memset( results, 0, sizeof( results ) );
        results[0].buffer_type = MYSQL_TYPE_LONG;
        results[0].buffer = (char *)&type;
        results[0].is_null = &is_null[0];
        results[0].length = 0;
        results[0].error = &errors[0];
        results[1].buffer_type = MYSQL_TYPE_STRING;
        results[1].buffer = (char *)validationName;
        results[1].buffer_length = 30;
        results[1].is_null = &is_null[1];
        results[1].length = &len[0];
        results[1].error = &errors[1];
        results[2].buffer_type = MYSQL_TYPE_STRING;
        results[2].buffer = (char *)validationRule;
        results[2].buffer_length = 254;
        results[2].is_null = &is_null[2];
        results[2].length = &len[1];
        results[2].error = &errors[2];
        results[3].buffer_type = MYSQL_TYPE_STRING;
        results[3].buffer = (char *)validationError;
        results[3].buffer_length = 254;
        results[3].is_null = &is_null[3];
        results[3].length = &len[2];
        results[3].error = &errors[3];
        if( mysql_stmt_bind_result( stmt, results ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        if( mysql_stmt_store_result( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    if( !result )
    {
        while( !mysql_stmt_fetch( stmt ) )
        {

        }
    }
    if( !result )
    {
        mysql_free_result( meta );
        if( mysql_stmt_close( stmt ) )
        {
            std::wstring err = m_pimpl->m_myconv.from_bytes( mysql_error( m_db ) );
            errorMsg.push_back( err );
            result = 1;
        }
    }
    return result;
}

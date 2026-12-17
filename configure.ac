dnl Process this file with autoconf to produce a configure script.
dnl Created by Anjuta application wizard.

AC_INIT([dbhandler],[0.1])

AM_MAINTAINER_MODE([enable])

AC_CONFIG_HEADERS([config.h])

AM_INIT_AUTOMAKE([1.11 subdir-objects])

AM_SILENT_RULES([yes])

AC_PROG_CC

PKG_PROG_PKG_CONFIG

AC_PROG_AWK
AC_PROG_GREP

AC_CONFIG_MACRO_DIRS([m4])

#AC_CHECK_PROG(ODBC,odbc_config,yes)
#if test x"${ODBC}" == x"yes" ; then
#	ODBC_CFLAGS=`odbc_config --cflags`
#	ODBC_LIBS="`odbc_config --libs` -lodbcinst"
#	AC_MSG_NOTICE(ODBC_CONFIG Variable is $ODBC_CFLAGS)
#	AC_MSG_NOTICE(ODBC_CONFIG Variable is $ODBC_LIBS)
#else
	ODBC_CFLAGS=`pkg-config odbc --cflags`
	ODBC_LIBS=`pkg-config odbc odbcinst --libs`
	AC_MSG_NOTICE(PKG-CONFIG Variable is $ODBC_CFLAGS)
	AC_MSG_NOTICE(PKG-CONFIG Variable is $ODBC_LIBS)
#fi

AC_ARG_WITH([unixODBC],
    [AS_HELP_STRING([--with-unixODBC=DIR], [path to unixODBC installation])],
    [unixODBC_dir="$withval"],
    [unixODBC_dir=/usr])

#ODBC_HEADER=`find / -name "sqlext.h" 2>/dev/null | xargs grep -l unixODBC` 
#AC_MSG_NOTICE( ODBC HEADER Variable is $ODBC_HEADER )
#ODBCPATH=`AS_DIRNAME(["$ODBC_HEADER"])`
#AC_MSG_NOTICE( ODBC PATH Variable is $ODBCPATH)

AC_SUBST(ODBC_CFLAGS)
AC_SUBST(ODBC_LIBS)
FULLPATH=`readlink -f "$unixODBC_dir/sqlext.h"`
AC_DEFINE_UNQUOTED([ODBCPATH], ["$FULLPATH"], [Path to unixODBC installation])
AC_SUBST([ODBCPATH], [$unixODBC_dir])
#AC_DEFINE_UNQUOTED([ODBCPATH], [""$unixODBC_dir"/sqlext.h"])

AC_PATH_PROG([PG_CONFIG], [pg_config], [no])
if test "x$PG_CONFIG" = "xno"; then
    POSTGRESQL_VERSION=`pkg-config --modversion libpq`
    POSTGRES_CXXFLAGS=`pkg-config --cflags libpq`
    POSTGRES_LIBS=`pkg-config --libs libpq`
else
    POSTGRESQL_VERSION=`$PG_CONFIG --version | sed -e 's#PostgreSQL ##'`
    POSTGRES_CXXFLAGS="-I`$PG_CONFIG --includedir`"
    POSTGRES_LIBS="-L`$PG_CONFIG --libdir` -lpq"
fi
AC_MSG_NOTICE([Found PostgreSQL version: $POSTGRESQL_VERSION])

AC_SUBST(POSTGRES_CXXFLAGS)
AC_SUBST(POSTGRES_LIBS)

AC_PATH_PROG([MYSQL_CONFIG], [mysql_config], [no])
if test "x$PG_CONFIG" = "xno"; then
    MYSQL_CXXFLAGS="`pkg-config --cflags` mysqlclient"
    MYSQ_LIBS="`pkg-config --libs` mysqlclient"
else
    MYSQL_CXXFLAGS=`$MYSQL_CONFIG --cflags`
    MYSQL_LIBS=`$MYSQL_CONFIG --libs`
fi
MYSQL_VERSION=`mysql --version | awk '{ print $3 }'`
AC_MSG_NOTICE([Found MySQL version: $MYSQL_VERSION])

AC_SUBST(MYSQL_CXXFLAGS)
AC_SUBST(MYSQL_LIBS)

[SQLANY=$(set | $GREP -E 'SQLANY[0-9]{1,}' | $AWK -F= '{ print $2}')]
AC_MSG_NOTICE([SQLANY variable is $SQLANY])
AC_SUBST([SQLANY])

WXCONFIG=wx-config
AC_ARG_WITH(wx-config,
[[  --with-wx-config=FILE
    Use the given path to wx-config when determining
    wxWidgets configuration; defaults to "wx-config"]],
[
    if test "$withval" != "yes" -a "$withval" != ""; then
        WXCONFIG=$withval
    fi
])
AC_MSG_CHECKING([wxWidgets version])
if wxversion=`$WXCONFIG --version`; then
    AC_MSG_RESULT([$wxversion])
else
    AC_MSG_RESULT([not found])
    AC_MSG_ERROR([wxWidgets is required. Try --with-wx-config.])
fi

WX_CPPFLAGS="`$WXCONFIG --cppflags`"
WX_CXXFLAGS="`$WXCONFIG --cxxflags`"
WX_LIBS="`$WXCONFIG --libs std,stc,propgrid`"
DBTOOLKIT=""

if wx-config --list | grep -i default | grep -i qt ; then
    AC_MSG_NOTICE([Qt build found])
    AX_HAVE_QT()
    AS_IF([test "$have_qt" = yes], [
        WX_CXXFLAGS="$WX_CXXFLAGS $QT_CXXFLAGS"
        WX_LIBS="$WX_LIBS $QT_LIBS"
    ])
    DBTOOLKIT="-D__DBQT__"
fi 

if wx-config --list | grep -i default | grep -i gtk ; then
    AC_MSG_NOTICE([GTK build found])
    WX_CXXFLAGS="$WX_CXXFLAGS `pkg-config --cflags gtk+-3.0`"
    WX_LIBS="$WX_LIBS `pkg-config --libs gtk+-3.9`"
    DBTOOLKIT="-D__DBGTK__"
fi

AC_SUBST(WX_CPPFLAGS)
AC_SUBST(WX_CXXFLAGS)
AC_SUBST(WX_LIBS)
AC_SUBST(DBTOOLKIT)

AC_PROG_CPP
AC_PROG_CXX


dnl ***************************************************************************
dnl Internationalization
dnl ***************************************************************************
IT_PROG_INTLTOOL([0.35.0])

GETTEXT_PACKAGE=dbhandler
AC_SUBST(GETTEXT_PACKAGE)
AC_DEFINE_UNQUOTED(GETTEXT_PACKAGE,"$GETTEXT_PACKAGE", [GETTEXT package name])
AM_GLIB_GNU_GETTEXT



LT_INIT




AC_CONFIG_FILES([
Makefile
po/Makefile.in
dbinterface/Makefile
libsqlite/Makefile
libodbc/Makefile
libmysql/Makefile
libpostgres/Makefile
libsqlany/Makefile
libshapeframework/Makefile
libfieldswindow/Makefile
libdialogs/Makefile
libdbloader/Makefile
libdbwindow/Makefile
dbhandler/Makefile
libhelpers/Makefile
libtabledataedit/Makefile
libtablewindow/Makefile
libpropertypages/Makefile
liblibrary/Makefile
])
AC_OUTPUT

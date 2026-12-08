IF(ENABLE_LIBWTTEST)
  # Tests source that do not require multi-threading.
  # The tests requiring multi-threading are added conditionally below.
  SET(TEST_SOURCES
    test.C
    any/AnyTest.C
    auth/AuthUtilsTest.C
    auth/BCryptTest.C
    auth/SHA1Test.C
    auth/TotpTest.C
    configuration/ConfigurationFileParsingTest.C
    configuration/DefaultConfigTest.C
    configuration/EntryPointTest.C
    core/BindTest.C
    core/ObservingPtrTest.C
    chart/WChartTest.C
    json/JsonParserTest.C
    json/JsonSerializerTest.C
    json/JsonValueTest.C
    http/CookieTest.C
    formdelegate/WFormDelegate.C
    layouts/WBorderLayoutTest.C
    layouts/WBoxLayoutTest.C
    layouts/WFitLayoutTest.C
    layouts/WGridLayoutTest.C
    logger/ConcurentLoggingTest.C
    mail/MailClientTest.C
    mail/MailMessageTest.C
    matrix/MatrixTest.C
    models/utilities.h models/utilities.C
    models/WAggregateProxyModelTest.C
    models/WBatchEditProxyModelTest.C
    models/WIdentityProxyModelTest.C
    models/WFormModelTest.C
    models/WModelIndexTest.C
    models/WReadOnlyProxyModelTest.C
    models/WSortFilterProxyModelTest.C
    models/WStandardItemModelTest.C
    models/WStringListModelTest.C
    private/EscapeTest.C
    private/EventDecodeTest.C
    private/HttpTest.C
    private/CExpressionParserTest.C
    private/ColorTest.C
    private/I18n.C
    private/MultipartParseTest.C
    private/SessionFromCookieTest.C
    private/UrlManipTest.C
    render/BlockCssPropertyTest.C
    render/CssParserTest.C
    render/CssSelectorTest.C
    render/SpecificityTest.C
    render/WTextRendererTest.C
    strings/WMessageResourcesTest.C
    strings/WStringTest.C
    types/WDateTest.C
    types/WDateTimeTest.C
    types/WTimeTest.C
    utf8/Utf8Test.C
    utf8/XmlTest.C
    utils/Base32Test.C
    utils/Base64Test.C
    utils/DateUtils.C
    utils/EraseWord.C
    utils/HtmlEncode.C
    utils/InfraUtils.C
    utils/ParseNumber.C
    utils/RoundJsString.C
    utils/XmlUtils.C
    validators/WEmailValidator.C
    validators/WStackedValidator.C
    widgets/DisabledTest.C
    widgets/GlobalOptionTest.C
    widgets/RtlSideTest.C
    widgets/StylingTest.C
    widgets/WAnchorTest.C
    widgets/WCompositeWidgetTest.C
    widgets/WContainerWidgetTest.C
    widgets/WDateEditTest.C
    widgets/WDateTimeEditTest.C
    widgets/WDialogTest.C
    widgets/WGroupBoxTest.C
    widgets/WLineEditTest.C
    widgets/WMenuTest.C
    widgets/WPasswordEditTest.C
    widgets/WPopupMenuTest.C
    widgets/WSpinBoxTest.C
    widgets/WStackedWidgetTest.C
    widgets/WTabWidgetTest.C
    widgets/WTemplateTest.C
    widgets/WTextTest.C
    widgets/WTimeEditTest.C
    widgets/WTreeViewTest.C
    length/WLengthTest.C
    color/WColorTest.C
    paintdevice/WSvgTest.C
    payment/MoneyTest.C
    locale/LocaleNumberTest.C
    trampoline/RefEncoder.C
    signals/SignalTest.C
    wdatetime/WDateTimeTest.C
    web/DomElementTest.C
    web/RefEncoderTest.C
    web/XSSFilterTest.C
  )

  if (MULTI_THREADED)
    # Add tests that require multi-threading.
    set(TEST_SOURCES ${TEST_SOURCES}
      core/BindStressTest.C
      http/HttpClientTest.C
      testenvironment/TestEnvironmentTest.C
    )
  endif()

  set(thirdpartysources
    test.C
    thirdparty/qrcodegen/QrCode.C
  )

  add_executable(thirdpartytest.wt ${thirdpartysources})
  set_target_properties(thirdpartytest.wt PROPERTIES FOLDER "test/thirdparty")
  target_link_libraries(thirdpartytest.wt PRIVATE wt wttest ${BOOST_TEST_LIBRARIES})

  if(TARGET Boost::headers)
    target_link_libraries(thirdpartytest.wt PRIVATE Boost::headers)
  endif()

  if(WT_WITH_SSL)
    target_link_libraries(thirdpartytest.wt PRIVATE ${OPENSSL_LIBRARIES})
  endif()

  IF (WT_HAS_WRASTERIMAGE)
     SET(TEST_SOURCES ${TEST_SOURCES}
       paintdevice/WRasterTest.C
     )
  ENDIF(WT_HAS_WRASTERIMAGE)

  if(WT_WITH_SSL)
    set(TEST_SOURCES ${TEST_SOURCES} utils/SslUtils.C)
  endif()

  #  Shared Windows build fix for WT_RETHROW
  if(MSVC AND NOT SHARED_LIBS)
    set(TEST_SOURCES ${TEST_SOURCES}  ../src/web/RefEncoder.C ../src/web/WebUtils.C)
  elseif(NOT MSVC)
    set(TEST_SOURCES ${TEST_SOURCES}  ../src/web/RefEncoder.C ../src/web/WebUtils.C)
  endif()

  ADD_EXECUTABLE(test.wt
    ${TEST_SOURCES}
  )

  IF(MSVC)
    SET_TARGET_PROPERTIES(test.wt PROPERTIES FOLDER "test")
  ENDIF(MSVC)

  TARGET_LINK_LIBRARIES(test.wt PRIVATE wt wttest ${BOOST_TEST_LIBRARIES} ${BOOST_FS_LIB} ${WT_THREAD_LIB})

  if(MSVC AND SHARED_LIBS)
    target_compile_definitions(wt PRIVATE WT_RETHROW=ON)
    target_compile_definitions(test.wt PRIVATE WT_TEST_CONFIG_XML=\"${WT_BINARY_DIR}/wt_config.xml\")
  else()
    target_compile_definitions(test.wt PRIVATE WT_TEST_CONFIG_XML=\"${WT_BINARY_DIR}/wt_config.xml\" WT_RETHROW=ON)
  endif()

  IF(TARGET Boost::headers)
    TARGET_LINK_LIBRARIES(test.wt PRIVATE Boost::headers)
  ENDIF()

  if(WT_WITH_SSL)
    target_link_libraries(test.wt PRIVATE ${OPENSSL_LIBRARIES})
  endif()

  # The temporary-file hooks getTempDir() and createTempFileName() are declared
  # weak in FileUtils.C so applications can replace them at link time. A strong
  # override applies to the *whole* binary, so these override tests must not be
  # linked into test.wt or test.http: that would silently replace the hook for
  # every other test in that binary -- including the security-sensitive http
  # tests -- with a copy that can drift from the real implementation.
  #
  # Each hook therefore gets its own dedicated executable that overrides only
  # that hook and exercises the real library implementation of the other one
  # (the getTempDir test relies on the library's createTempFileName() picking up
  # the replaced getTempDir(), which also proves runtime interposition in shared
  # builds). The hooks are only weak with GNU-compatible compilers on non-Windows
  # platforms; elsewhere the definition stays strong and cannot be replaced, so
  # the tests are not built.
  if(NOT WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_executable(test.fileutils-temp-dir-override
      test.C
      utils/GetTempDirOverrideTest.C
    )
    add_executable(test.fileutils-create-temp-override
      test.C
      utils/CreateTempFileNameOverrideTest.C
    )
    foreach(fileutils_override_test
        test.fileutils-temp-dir-override
        test.fileutils-create-temp-override)
      target_link_libraries(${fileutils_override_test}
        PRIVATE wt wttest ${BOOST_TEST_LIBRARIES} ${BOOST_FS_LIB} ${WT_THREAD_LIB})
      if(TARGET Boost::headers)
        target_link_libraries(${fileutils_override_test} PRIVATE Boost::headers)
      endif()
      if(WT_WITH_SSL)
        target_link_libraries(${fileutils_override_test} PRIVATE ${OPENSSL_LIBRARIES})
      endif()
    endforeach()
  endif()

  IF(ENABLE_LIBWTDBO)
    # Test all dbo backends
    SET(DBO_TEST_SOURCES
      test.C
      dbo/DboTest.C
      dbo/DboTest2.C
      dbo/DboTest3.C
      dbo/DboTest4.C
      dbo/DboTest5.C
      dbo/DboTest6.C
      dbo/DboTest7.C
      dbo/DboTest8.C
      dbo/DboTest9.C
      dbo/Benchmark.C
      dbo/Benchmark2.C
      dbo/JsonTest.C
      dbo/JsonTest2.C
      dbo/AuthDboTest.C
      dbo/DboTestCompositeKey.C
      dbo/FixedConnectionPoolTest.C
      dbo/SqlConnectionTests.C
      auth/PasswordServiceTest.C
      auth/TotpProcessTest.C
      private/DboImplTest.C
    )

    IF(HAVE_POSTGRES)
      ADD_EXECUTABLE(       test.postgres ${DBO_TEST_SOURCES})
      TARGET_LINK_LIBRARIES(test.postgres wt wttest wtdbo wtdbopostgres ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.postgres PROPERTIES COMPILE_FLAGS "-DPOSTGRES")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.postgres PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.postgres Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Postgres backend")
    ENDIF(HAVE_POSTGRES)

    IF(HAVE_MYSQL)
      ADD_EXECUTABLE(       test.mysql ${DBO_TEST_SOURCES})
      TARGET_LINK_LIBRARIES(test.mysql wt wttest wtdbo wtdbomysql ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.mysql PROPERTIES COMPILE_FLAGS "-DMYSQL")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.mysql PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.mysql Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Mysql backend")
    ENDIF(HAVE_MYSQL)

    IF(HAVE_ORACLE)
      ADD_EXECUTABLE(       test.oracle ${DBO_TEST_SOURCES})
      TARGET_LINK_LIBRARIES(test.oracle wt wttest wtdbo wtdbooracle ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.oracle PROPERTIES COMPILE_FLAGS "-DORACLE")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.oracle PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.oracle Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Oracle backend")
    ENDIF(HAVE_ORACLE)

    IF(HAVE_FIREBIRD)
      ADD_EXECUTABLE(       test.firebird ${DBO_TEST_SOURCES})
      TARGET_LINK_LIBRARIES(test.firebird wt wttest wtdbo wtdbofirebird ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.firebird PROPERTIES COMPILE_FLAGS "-DFIREBIRD")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.firebird PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.firebird Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Firebird backend")
    ENDIF(HAVE_FIREBIRD)

    IF(HAVE_SQLITE)
      ADD_EXECUTABLE(       test.sqlite3 ${DBO_TEST_SOURCES} dbo/SqliteTest.C)
      TARGET_LINK_LIBRARIES(test.sqlite3 wt wttest wtdbo wtdbosqlite3 ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.sqlite3 PROPERTIES COMPILE_FLAGS "-DSQLITE3")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.sqlite3 PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.sqlite3 Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Sqlite3 backend")
    ENDIF(HAVE_SQLITE)

    IF(HAVE_MSSQLSERVER)
      ADD_EXECUTABLE(       test.mssqlserver ${DBO_TEST_SOURCES})
      TARGET_LINK_LIBRARIES(test.mssqlserver wt wttest wtdbo wtdbomssqlserver ${BOOST_TEST_LIBRARIES})
      SET_TARGET_PROPERTIES(test.mssqlserver PROPERTIES COMPILE_FLAGS "-DMSSQLSERVER")
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.mssqlserver PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.mssqlserver Boost::headers)
      ENDIF()
      MESSAGE("** Testing Wt::Dbo using Microsoft SQL Server backend")
    ENDIF(HAVE_MSSQLSERVER)
  ENDIF(ENABLE_LIBWTDBO)

  INCLUDE_DIRECTORIES(${WT_SOURCE_DIR}/src)

  IF (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/interactive)
    SUBDIRS(interactive)
  ENDIF (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/interactive)

  IF(CONNECTOR_HTTP)
    # Tests source that do not require multi-threading.
    # The tests requiring multi-threading are added conditionally below.
    SET(HTTP_TEST_SOURCES
      test.C
    )

    if (MULTI_THREADED)
      # Add tests that require multi-threading.
      set(HTTP_TEST_SOURCES ${HTTP_TEST_SOURCES}
        http/HttpClientServerTest.C
        http/BotTest.C
        http/WebSocketTest.C
        resource/WStreamResourceTest.C
        resource/WResourceTest.C
      )

      SUBDIRS(
        selenium
      )
    endif()

    if (NOT (WT_CPP17_FILESYSTEM_IMPLEMENTATION STREQUAL "std" OR BOOST_FS_LIB))
      message(STATUS "** Not building test.http: requires std::filesystem or boost_filesystem library.")
    else()

      ADD_EXECUTABLE(test.http ${HTTP_TEST_SOURCES})

      if(DEBUG_JS)
        target_compile_definitions(test.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
      endif()

      TARGET_LINK_LIBRARIES(test.http PRIVATE wt wthttp ${WT_THREAD_LIB} ${BOOST_TEST_LIBRARIES} ${BOOST_FS_LIB})
      IF(MSVC)
        SET_TARGET_PROPERTIES(test.http PROPERTIES FOLDER "test")
      ENDIF(MSVC)
      IF(TARGET Boost::headers)
        TARGET_LINK_LIBRARIES(test.http PRIVATE Boost::headers)
      ENDIF()
      if(WT_WITH_SSL)
        target_link_libraries(test.http PRIVATE ${OPENSSL_LIBRARIES})
      endif()
    endif()
  ENDIF(CONNECTOR_HTTP)

  if (CONNECTOR_HTTP AND ENABLE_LIBWTDBO)
    if (NOT (WT_CPP17_FILESYSTEM_IMPLEMENTATION STREQUAL "std" OR BOOST_FS_LIB))
      message(STATUS "** Not building dbo-http tests: requires std::filesystem or boost_filesystem library.")
    else()
      # Tests source that do not require multi-threading.
      # The tests requiring multi-threading are added conditionally below.
      set(DBO_HTTP_TEST_SOURCES
        test.C
      )

      if (MULTI_THREADED)
        # Add tests that require multi-threading.
        set(DBO_HTTP_TEST_SOURCES ${DBO_HTTP_TEST_SOURCES}
          dbo/http/AuthDboHttpTest.C
        )
      endif()

      set(DBO_HTTP_LIBS wt wtdbo wthttp ${WT_THREAD_LIB} ${BOOST_FS_LIB} ${BOOST_TEST_LIBRARIES})

      if (WT_WITH_SSL)
        set(DBO_HTTP_LIBS ${DBO_HTTP_LIBS} ${OPENSSL_LIBRARIES})
      endif()

      IF(HAVE_POSTGRES)
        ADD_EXECUTABLE(       test.postgres.http ${DBO_HTTP_TEST_SOURCES})
        if (DEBUG_JS)
          target_compile_definitions(test.postgres.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.postgres.http ${DBO_HTTP_LIBS} wtdbopostgres)
        SET_TARGET_PROPERTIES(test.postgres.http PROPERTIES COMPILE_FLAGS "-DPOSTGRES")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.postgres.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.postgres.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Postgres backend")
      ENDIF(HAVE_POSTGRES)

      IF(HAVE_MYSQL)
        ADD_EXECUTABLE(       test.mysql.http ${DBO_HTTP_TEST_SOURCES})
        if (DEBUG_JS)
          target_compile_definitions(test.mysql.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.mysql.http ${DBO_HTTP_LIBS} wtdbomysql)
        SET_TARGET_PROPERTIES(test.mysql.http PROPERTIES COMPILE_FLAGS "-DMYSQL")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.mysql.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.mysql.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Mysql backend")
      ENDIF(HAVE_MYSQL)

      IF(HAVE_ORACLE)
        ADD_EXECUTABLE(       test.oracle.http ${DBO_HTTP_TEST_SOURCES})
        if (DEBUG_JS)
          target_compile_definitions(test.oracle.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.oracle.http ${DBO_HTTP_LIBS} wtdbooracle)
        SET_TARGET_PROPERTIES(test.oracle.http PROPERTIES COMPILE_FLAGS "-DORACLE")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.oracle.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.oracle.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Oracle backend")
      ENDIF(HAVE_ORACLE)

      IF(HAVE_FIREBIRD)
        ADD_EXECUTABLE(       test.firebird.http ${DBO_HTTP_TEST_SOURCES})
        if (DEBUG_JS)
          target_compile_definitions(test.firebird.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.firebird.http ${DBO_HTTP_LIBS} wtdbofirebird)
        SET_TARGET_PROPERTIES(test.firebird.http PROPERTIES COMPILE_FLAGS "-DFIREBIRD")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.firebird.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.firebird.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Firebird backend")
      ENDIF(HAVE_FIREBIRD)

      IF(HAVE_SQLITE)
        ADD_EXECUTABLE(       test.sqlite3.http ${DBO_HTTP_TEST_SOURCES} dbo/SqliteTest.C)
        if (DEBUG_JS)
          target_compile_definitions(test.sqlite3.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.sqlite3.http ${DBO_HTTP_LIBS} wtdbosqlite3)
        SET_TARGET_PROPERTIES(test.sqlite3.http PROPERTIES COMPILE_FLAGS "-DSQLITE3")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.sqlite3.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
          TARGET_LINK_LIBRARIES(test.sqlite3.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Sqlite3 backend")
      ENDIF(HAVE_SQLITE)

      IF(HAVE_MSSQLSERVER)
        ADD_EXECUTABLE(       test.mssqlserver.http ${DBO_HTTP_TEST_SOURCES})
        if (DEBUG_JS)
          target_compile_definitions(test.mssqlserver.http PRIVATE "WT_DEBUG_JS=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        TARGET_LINK_LIBRARIES(test.mssqlserver.http ${DBO_HTTP_LIBS} wtdbomssqlserver)
        SET_TARGET_PROPERTIES(test.mssqlserver.http PROPERTIES COMPILE_FLAGS "-DMSSQLSERVER")
        IF(MSVC)
          SET_TARGET_PROPERTIES(test.mssqlserver.http PROPERTIES FOLDER "test")
        ENDIF(MSVC)
        IF(TARGET Boost::headers)
            TARGET_LINK_LIBRARIES(test.mssqlserver.http Boost::headers)
        ENDIF()
        MESSAGE("** Testing Wt::Dbo using Microsoft SQL Server backend")
      ENDIF(HAVE_MSSQLSERVER)
    endif()
  endif(CONNECTOR_HTTP AND ENABLE_LIBWTDBO)

ELSE (ENABLE_LIBWTTEST)
  MESSAGE("** libwttest disabled, not building tests")
ENDIF (ENABLE_LIBWTTEST)

#ifndef MYSQLEDITOR_QUERIES_H
#define MYSQLEDITOR_QUERIES_H

#include <string_view>

namespace sql {
    // language=MySQL
    inline constexpr std::string_view SHOW_DATABASES = R"(
    SHOW DATABASES;
    )";

    // language=MySQL
    inline constexpr std::string_view GET_TABLES = R"(
    SELECT
    TABLE_NAME,
    TABLE_TYPE,
    ENGINE,
    TABLE_ROWS
    FROM INFORMATION_SCHEMA.TABLES
    WHERE TABLE_SCHEMA = {{db}}
    ORDER BY TABLE_NAME;
    )";

    // language=MySQL
    inline constexpr std::string_view PREVIEW_TABLE = R"(
    SELECT *
    FROM {{db}}.{{table}}
    {{order}}
    LIMIT {{limit}} OFFSET {{offset}};
    )";

    // language=MySQL
    inline constexpr std::string_view GET_PRIMARY_KEYS = R"(
    SELECT COLUMN_NAME
    FROM INFORMATION_SCHEMA.KEY_COLUMN_USAGE
    WHERE TABLE_SCHEMA = {{db}}
    AND TABLE_NAME = {{table}}
    AND CONSTRAINT_NAME = 'PRIMARY'
    ORDER BY ORDINAL_POSITION;
    )";

    // language=MySQL
    inline constexpr std::string_view UPDATE_CELL = R"(
    UPDATE {{db}}.{{table}}
    SET {{column}} = {{value}}
    WHERE {{where}}
    LIMIT 1;
    )";

    // language=MySQL
    inline constexpr std::string_view UPDATE_CELL_NULL = R"(
    UPDATE {{db}}.{{table}}
    SET {{column}} = NULL
    WHERE {{where}}
    LIMIT 1;
    )";

    // language=MySQL
    inline constexpr std::string_view GET_COLUMNS = R"(
    SELECT COLUMN_NAME, COLUMN_TYPE, IS_NULLABLE, (COLUMN_DEFAULT IS NOT NULL) AS HAS_DEFAULT,
    COALESCE(COLUMN_DEFAULT, '') AS DEFAULT_VAL,
    COALESCE(EXTRA, '') AS EXTRA
    FROM INFORMATION_SCHEMA.COLUMNS
    WHERE TABLE_SCHEMA = {{db}}
    AND TABLE_NAME = {{table}}
    ORDER BY ORDINAL_POSITION;
    )";

    // language=MySQL
    inline constexpr std::string_view INSERT_ROW = R"(
    INSERT INTO {{db}}.{{table}}
    ({{columns}}) VALUES ({{values}});
    )";

    // language=MySQL
    inline constexpr std::string_view INSERT_ROW_DEFAULT = R"(
    INSERT INTO {{db}}.{{table}}
    () VALUES ();
    )";
    
    // language=MySQL
    inline constexpr std::string_view DELETE_ROW = R"(
    DELETE FROM {{db}}.{{table}}
    WHERE {{where}}
    LIMIT 1;
    )";
}

#endif

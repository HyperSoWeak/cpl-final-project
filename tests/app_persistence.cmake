string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef run_id)
set(test_dir "${TEST_ROOT}/app-persistence-${run_id}")
file(MAKE_DIRECTORY "${test_dir}/data/raw")
file(WRITE "${test_dir}/data/raw/shops.csv"
    "name,address,lat,lng,category\nTest Shop,Test Address,0,0,CAT\n")
file(WRITE "${test_dir}/data/raw/products.csv"
    "shop_name,name,price,vegetarian,spicy,allergens\nTest Shop,Test Dish,120,yes,2,soy\nTest Shop,Bad Spice,100,no,-1,\n")

function(run_app input expected_code)
    file(WRITE "${test_dir}/input.txt" "${input}")
    execute_process(COMMAND "${APP}"
        WORKING_DIRECTORY "${test_dir}"
        INPUT_FILE "${test_dir}/input.txt"
        OUTPUT_VARIABLE output ERROR_VARIABLE error
        RESULT_VARIABLE code TIMEOUT 30 ENCODING UTF-8)
    if(NOT "${code}" STREQUAL "${expected_code}")
        message(FATAL_ERROR "App exited with ${code}, expected ${expected_code}\n${error}\n${output}")
    endif()
    set(app_output "${output}" PARENT_SCOPE)
    set(app_error "${error}" PARENT_SCOPE)
endfunction()

# The app finds the real map next to its executable, so checkout asks for a destination (1-8).
# Test shops are at 0,0, which keeps them off the map.
# Checkpoint after each role returns, including a return caused by EOF.
run_app("*\n1\n1\na 1 2 no sauce\nc\n2\nq\n2\n2\ny 1\ne 1\nNew Dish\n140\nq\n3\na 1\nx 1\na 1\np 1\ns 1\nd 1\n" 0)
if(NOT app_output MATCHES "O0001 已送達完成" OR
   NOT app_output MATCHES "已釋出訂單 O0001" OR
   NOT app_output MATCHES "暴風雪")
    message(FATAL_ERROR "Delivery never reached the completed state")
endif()
file(REMOVE_RECURSE "${test_dir}/data/raw")
# Test Shop is not in the real catalog, so after a restart it counts as the seller's own shop.
run_app("1\n1\ni 1\nq\n2\n1\nf\n" 0)
foreach(expected "O0001[^\n]*已完成" "CAT" "New Dish" "辣2" "soy")
    if(NOT app_output MATCHES "${expected}")
        message(FATAL_ERROR "Restart did not restore ${expected}")
    endif()
endforeach()
file(READ "${test_dir}/data/products.txt" products)
if(NOT products MATCHES "New Dish[|]140.*soy" OR products MATCHES "Bad Spice")
    message(FATAL_ERROR "Product metadata was not saved")
endif()

# A malformed row after valid data must never trigger fallback or overwrite.
set(orders_path "${test_dir}/data/orders.txt")
file(READ "${orders_path}" orders)
if(NOT orders MATCHES "Completed.*Delivered.*no sauce[|]總圖[|]25[.]0")
    message(FATAL_ERROR "The order status, delivery status, item note, or destination was not saved")
endif()
file(APPEND "${orders_path}" "invalid row\n")
file(SHA256 "${orders_path}" before)
run_app("q\n" 1)
file(SHA256 "${orders_path}" after)
if(NOT app_error MATCHES "orders.txt" OR NOT before STREQUAL after)
    message(FATAL_ERROR "Corrupt order data was overwritten or the error omitted the file")
endif()

# Reject duplicate IDs during startup, before a read-only visit can trigger a save.
file(WRITE "${orders_path}" "${orders}${orders}")
file(SHA256 "${orders_path}" before)
run_app("1\nq\nq\n" 1)
file(SHA256 "${orders_path}" after)
if(NOT app_error MATCHES "載入資料失敗.*orders.txt" OR NOT before STREQUAL after)
    message(FATAL_ERROR "Duplicate orders reached the TUI or were rewritten")
endif()

# A waiting order without a delivery would otherwise appear only on the main menu.
file(WRITE "${orders_path}" "O0001|U0001|S0001|100|WaitingDriver|||||\n")
file(SHA256 "${orders_path}" before)
run_app("3\na 1\nq\nq\n" 1)
file(SHA256 "${orders_path}" after)
if(NOT app_error MATCHES "載入資料失敗.*orders.txt" OR NOT before STREQUAL after)
    message(FATAL_ERROR "Invalid delivery data reached the TUI or was rewritten")
endif()

# Import files from the previous version without losing the seed metadata or saved prices.
file(MAKE_DIRECTORY "${test_dir}/data/raw")
file(WRITE "${test_dir}/data/raw/shops.csv"
    "name,address,lat,lng,category\nTest Shop,Test Address,0,0,CAT\n")
file(WRITE "${test_dir}/data/raw/products.csv"
    "shop_name,name,price,vegetarian,spicy,allergens\nTest Shop,Test Dish,120,yes,2,soy\n")

file(WRITE "${orders_path}" "${orders}")
file(WRITE "${test_dir}/data/shops.txt" "S0001|U0002|Test Shop|Test Address|1\n")
file(WRITE "${test_dir}/data/products.txt" "P0001|S0001|Test Dish|150|1\n")
run_app("1\n1\ni 1\nq\nq\n" 0)
if(NOT app_output MATCHES "soy")
    message(FATAL_ERROR "Legacy catalog metadata was not restored in memory")
endif()
run_app("5\nnewbuyer\n1234\n1\nq\n" 0)
file(READ "${test_dir}/data/products.txt" migrated)
if(NOT migrated MATCHES "Test Dish[|]150.*soy")
    message(FATAL_ERROR "Legacy catalog migration lost its price or seed metadata")
endif()

# Follow the guide with an order at the second shop.
file(REMOVE "${orders_path}" "${test_dir}/data/shops.txt" "${test_dir}/data/products.txt")
file(APPEND "${test_dir}/data/raw/shops.csv" "Second Shop,Other Address,0,0,CAT\n")
file(APPEND "${test_dir}/data/raw/products.csv" "Second Shop,Other Dish,100,no,0,\n")
run_app("h\nn\nb\n4\nq\n1\n1\nh\nq\ns 2\na 1\nc\n1\nq\n2\n2\nh\nq\ny 1\nq\n3\na 1\nn 1\nn 1\nn 1\nq\nq\n" 0)
foreach(page RANGE 1 4)
    if(NOT app_output MATCHES "GUIDE ${page}")
        message(FATAL_ERROR "Tutorial page ${page} was not displayed")
    endif()
endforeach()
file(READ "${orders_path}" tutorial_order)
if(NOT tutorial_order MATCHES "S0002[|]100[|]Completed.*Delivered")
    message(FATAL_ERROR "Tutorial could not complete an order at the second shop")
endif()

file(REMOVE_RECURSE "${test_dir}")

# 实际成功执行的命令（在仓库根目录；S: 为本机 review 目录短路径）。
# 每条最终退出码见验收记录.md。复现组合时 Destination 必须是新的目录。
$env:PATH='C:/Qt/6.11.2/mingw_64/bin;C:/Qt/Tools/mingw1310_64/bin;C:/Qt/Tools/Ninja;'+$env:PATH
$cmake='C:/Qt/Tools/CMake_64/bin/cmake.exe'
$ctest='C:/Qt/Tools/CMake_64/bin/ctest.exe'
$evidence='08_测试验收与交付清单/evidence/A/2026-11-29'
git -c http.proxy=http://127.0.0.1:65533 fetch origin --prune
& $cmake -S S:/repo/Qt_UI_Starter -B S:/build-a-final -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64 -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
& $cmake --build S:/build-a-final -j 4
& $ctest --test-dir S:/build-a-final --output-on-failure
& S:/build-a-final/fg_tests.exe -platform offscreen -o S:/a-main-progress.txt,txt
& "$evidence/prepare-combination.ps1" -Repository (Get-Location).Path -Destination S:/a-combined-final
& $cmake -S S:/a-combined-final/Qt_UI_Starter -B S:/build-a-combined-final -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64 -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
& $cmake --build S:/build-a-combined-final -j 4
& $ctest --test-dir S:/build-a-combined-final --output-on-failure
New-Item -ItemType Directory -Force S:/a-evidence-final | Out-Null
$env:FG_EVIDENCE_DIR='S:/a-evidence-final/screenshots'
& S:/build-a-combined-final/fg_tests.exe -platform offscreen -o S:/a-evidence-final/combined-qt-tests.txt,txt
& S:/build-a-combined-final/fg_tests_d.exe -platform offscreen -o S:/a-evidence-final/d-parent-tests.txt,txt
& S:/build-a-combined-final/tests/b/fg_tests_b.exe -platform offscreen -o S:/a-evidence-final/b-tests.txt,txt
foreach($name in @('reward','pet','petpage')){
 $arguments=@('-o',"S:/a-evidence-final/c-$name-tests.txt,txt")
 if($name -eq 'petpage'){$arguments+=@('-platform','offscreen')}
 & "S:/build-a-combined-final/tests/c/tst_c_$name.exe" @arguments
}
$env:FG_EVIDENCE_DIR='S:/a-evidence-final/windows-screenshots'
& S:/build-a-combined-final/fg_tests.exe -platform windows -o S:/a-evidence-final/windows-tests.txt,txt
& $cmake -S "S:/repo/$evidence" -B S:/build-a-acceptance-final -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64 -DFG_COMBINATION_SOURCE=S:/a-combined-final/Qt_UI_Starter -DFG_COMBINATION_BUILD=S:/build-a-combined-final -DCMAKE_BUILD_TYPE=Debug
& $cmake --build S:/build-a-acceptance-final -j 2
$env:PATH='S:/build-a-combined-final;'+$env:PATH
& S:/build-a-acceptance-final/a_acceptance.exe -platform offscreen -o S:/a-evidence-final/acceptance-results.txt,txt
# 上条实际退出码 6：保留六项成员业务失败。A 主回归与所有成员原有测试退出码均为 0。

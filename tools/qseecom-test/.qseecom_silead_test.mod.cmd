savedcmd_qseecom_silead_test.mod := printf '%s\n'   qseecom_silead_test.o | awk '!x[$$0]++ { print("./"$$0) }' > qseecom_silead_test.mod

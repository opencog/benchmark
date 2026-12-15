# Build file for the atomspace synthetic benchmarks

ADD_EXECUTABLE (atomspace_bm
	AtomSpaceBenchmark.cc
	atomspace_bm.cc
)

# The benchmark does not use the persist/storage machinery; it needs
# only the TLB (the thread-local atom buffer) from atomspace-storage.
TARGET_LINK_LIBRARIES (atomspace_bm
	${ATOMSPACE_TLB_LIBRARY}
	${ATOMSPACE_LIBRARIES}
	${COGUTIL_LIBRARY}
)

IF (HAVE_CYTHON)
	INCLUDE_DIRECTORIES (
		${Python3_INCLUDE_DIRS}
	)
	TARGET_LINK_LIBRARIES (atomspace_bm
		PythonEval
		# ${ATOMSPACE_PythonEval_LIBRARY}
		${Python3_LIBRARIES}
	)
ENDIF(HAVE_CYTHON)

INSTALL(TARGETS atomspace_bm RUNTIME DESTINATION "bin")

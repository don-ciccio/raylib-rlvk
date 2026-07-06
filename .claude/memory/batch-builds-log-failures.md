# Batch build loops that delete failed outputs must log each failure durably

The example-build loop removed the .exe on compile failure with stderr discarded; broken
linker flags and a transient file lock both produced silent "candidate missing" suite
results whose causes had to be reconstructed afterward.
Apply: on each failed item, print its name and first error line to the build log before
deleting anything.

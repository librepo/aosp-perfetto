import os
import sys

ROOT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(ROOT_DIR, 'src', 'trace_processor', 'python'))

from trace_processor.api import TraceProcessor
from trace_processor import *